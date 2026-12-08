import asyncio
import itertools
import json
import queue
import ssl
import threading
import time
import traceback
import warnings
import xml.etree.ElementTree as ElementTree


state_request_hz = 10  # Only used to check if request for full state should be sent
ss_instance = None

default_timeout = 5        # Seconds to wait for the result of an action
default_long_timeout = 60  # For long actions (freezing a clip, loading a plugin or an audio file, the audio device)


class ShepherdActionError(Exception):
    """An action Shepherd could not do (its text says why)."""


class ShepherdConnectionError(ShepherdActionError):
    """The connection to Shepherd was lost while waiting for the result of an action."""


class _PendingAction(object):
    """An action sent with a request id, waiting for its /actionResult."""

    def __init__(self):
        self.replies = queue.Queue()  # (status, error, result): 'started' and then ok or error for long actions


# The WebSocket callbacks: ss is the StateSynchronizer of the connection (ss_instance, the last one created, if None)

def ws_on_message(ws, message, ss=None):
    ss = ss or ss_instance
    if ss is None:
        return
    ss.ws_connection_ok = True
    if isinstance(message, bytes):
        message = message.decode('utf-8')  # websocket-client gives bytes with skip_utf8_validation

    address = message[:message.find(':')]
    data = message[message.find(':') + 1:]

    if address == '/app_started':
        ss.app_has_started()

    elif address == '/state_update':
        data_parts = data.split(';')
        update_type = data_parts[0]
        update_id = int(data_parts[1])
        if update_type == "addedChild":
            # The XML of the child might have ; characters
            update_data = [data_parts[2], data_parts[3], data_parts[4], ';'.join(data_parts[5:])]
        else:
            # propertyChanged (its value might have ; characters: see ShepherdBackendInterface.on_state_update) and
            # removedChild
            update_data = data_parts[2:]
        ss.apply_update(update_id, update_type, update_data)

    elif address == '/actionResult':
        # id;status;error;result JSON (the JSON might have ; characters)
        parts = data.split(';', 3)
        if len(parts) == 4:
            ss.action_result_received(parts[0], parts[1], parts[2], parts[3])

    elif address == '/full_state':
        # Split data at first ocurrence of ; instead of all ocurrences of ; as character ; might be in XML state portion
        split_at = data.find(';')
        ss.set_full_state(int(data[:split_at]), data[split_at + 1:])

    elif address == '/alive':
        # When using WS communication we don't need the /alive message to know the connection is alive as WS manages that
        pass


def ws_on_error(ws, error, ss=None):
    ss = ss or ss_instance
    if ss is not None:
        if ss.verbose_level >= 1:
            print("* WS connection error: {}".format(error))
            if 'Connection refused' not in str(error) and 'WebSocketConnectionClosedException' not in str(error):
                print(traceback.format_exc())
        ss.ws_connection_ok = False


def ws_on_close(ws, close_status_code, close_msg, ss=None):
    ss = ss or ss_instance
    if ss is not None:
        if ss.verbose_level >= 1:
            print("* WS connection closed: {} - {}".format(close_status_code, close_msg))
        ss.ws_connection_ok = False
        ss.fail_pending_actions('The connection to Shepherd was lost')
        ss.app_connection_lost()


def ws_on_open(ws, ss=None):
    ss = ss or ss_instance
    if ss is not None:
        if ss.verbose_level >= 1:
            print("* WS connection opened")
        ss.ws_connection_ok = True
        ss.app_has_started()


class WSConnectionThread(threading.Thread):

    reconnect_interval = 2
    last_time_tried_wss = True  # Start trying ws connection (instead of wss)

    def __init__(self, port, state_synchronizer, *args, host='localhost', **kwargs):
        super().__init__(*args, **kwargs)
        self.host = host
        self.port = port
        self.state_synchronizer = state_synchronizer

    def run(self):
        # Try to establish a connection with the websockets server
        # If it can't be established, tries again every self.reconnect_interval seconds
        # Because we don't know if the server will use wss or not, we alternatively try
        # one or the other
        import websocket  # websocket-client (only needed to connect)
        asyncio.set_event_loop(asyncio.new_event_loop())
        ss = self.state_synchronizer
        ss.ws_thread_ident = threading.get_ident()  # Callbacks run here: they can't wait for results
        while not ss.disconnected:
            try_wss = False #not self.last_time_tried_wss  # Force use of WS
            self.last_time_tried_wss = not self.last_time_tried_wss
            ws_endpoint = "ws{}://{}:{}/shepherd_coms/".format('s' if try_wss else '', self.host, self.port)
            ws = websocket.WebSocketApp(ws_endpoint,
                                        on_open=lambda ws: ws_on_open(ws, ss),
                                        on_message=lambda ws, message: ws_on_message(ws, message, ss),
                                        on_error=lambda ws, error: ws_on_error(ws, error, ss),
                                        on_close=lambda ws, code, msg: ws_on_close(ws, code, msg, ss))
            self.state_synchronizer.ws_connection = ws
            if self.state_synchronizer.verbose_level >= 1:
                print('* Connecting to WS server: {}'.format(ws_endpoint))
            ws.run_forever(sslopt={"cert_reqs": ssl.CERT_NONE}, skip_utf8_validation=True)
            if ss.disconnected:
                break
            if self.state_synchronizer.verbose_level >= 1:
                print('WS connection lost - will try connecting again in {} seconds'.format(self.reconnect_interval))
            end = time.time() + self.reconnect_interval
            while time.time() < end and not ss.disconnected:
                time.sleep(0.05)
    

class RequestStateThread(threading.Thread):

    def __init__(self, state_synchronizer, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.state_synchronizer = state_synchronizer

    def run(self):
        asyncio.set_event_loop(asyncio.new_event_loop())
        if self.state_synchronizer.verbose_level >= 1:
            print('* Starting loop to request state')
        while not self.state_synchronizer.disconnected:
            time.sleep(1.0/state_request_hz)
            if self.state_synchronizer.should_request_full_state:
                self.state_synchronizer.request_full_state()


class StateSynchronizer(object):

    ws_connection = None
    ws_connection_ok = False

    last_update_id = -1
    should_request_full_state = False
    full_state_requested = False
    last_time_full_state_requested = 0
    full_state_request_timeout = 5  # Seconds

    state_soup = None
    app = None

    verbose_level = None
    disconnected = False

    waits_for_results = False  # Whether actions wait for their result (with a connection to Shepherd)
    ws_thread_ident = None     # The thread of the connection (where the callbacks run)

    def __init__(self,
                 ws_port=8126,
                 verbose_level=1,
                 connect=True,
                 ws_host='localhost'):
        """ws_port, ws_host: where Shepherd's WebSocket server is (its About panel shows the address; another device
        needs "Other devices" allowed there). connect: whether to connect to the backend (False to use it without a
        backend, e.g. to feed it messages in tests with handle_ws_message)."""

        global ss_instance
        ss_instance = self
        self.verbose_level = verbose_level
        self._pending_actions = {}
        self._pending_lock = threading.Lock()
        self._request_ids = itertools.count(1)
        self._warned_no_wait_in_callback = False

        if not connect:
            return

        if ws_port is None:
            raise Exception('Web sockets port not properly configured')

        if self.verbose_level >= 1:
            print('* Using WebSockets to communicate with app')

            # Start websockets client to handle communication with app
        self.waits_for_results = True
        WSConnectionThread(ws_port, self, host=ws_host).start()

        # Start Thread to request state to app
        # This thread will request the full state if self.should_request_full_state is set to True
        # (which by default is false)
        RequestStateThread(self).start()
        self.should_request_full_state = True

    def disconnect(self):
        """Closes the connection to Shepherd (and stops its threads)."""
        self.disconnected = True
        self.fail_pending_actions('Disconnected from Shepherd')
        if self.ws_connection is not None:
            self.ws_connection.close()

    def can_wait(self):
        """Whether an action sent now can wait for its result: with a connection to Shepherd, and not on the thread of
        the connection (where the callbacks run, and the results arrive)."""
        if not self.waits_for_results:
            return False
        if threading.get_ident() == self.ws_thread_ident:
            if not self._warned_no_wait_in_callback:
                self._warned_no_wait_in_callback = True
                warnings.warn('pyshepherd: actions called from a callback (on_state_update_received...) are sent '
                              'without waiting for their result. Do the work in main() (see '
                              'ShepherdBackendControllerApp.run) to wait for results.')
            return False
        return True

    def send_msg_to_app(self, address, values, wait=True, timeout=None):
        """Sends an action. If wait (and it can wait, see can_wait), waits for Shepherd's reply: returns its result (a
        dict, e.g. {'effect': '<uuid>'}), and the local state already shows the change. Raises ShepherdActionError
        if the action failed, TimeoutError if no reply came in time (timeout: seconds, default_timeout if None).
        Without waiting, returns None."""
        message = address + ':' + ';'.join([str(value) for value in values])
        if not (wait and self.can_wait()):
            if self.ws_connection is not None and self.ws_connection_ok:
                self.ws_connection.send(message)
            return None
        if self.ws_connection is None or not self.ws_connection_ok:
            raise ShepherdConnectionError('Not connected to Shepherd')
        request_id = str(next(self._request_ids))
        pending = _PendingAction()
        with self._pending_lock:
            self._pending_actions[request_id] = pending
        try:
            self.ws_connection.send('#{} {}'.format(request_id, message))
            deadline = time.time() + (timeout if timeout is not None else default_timeout)
            while True:
                try:
                    status, error, result = pending.replies.get(timeout=max(0.0, deadline - time.time()))
                except queue.Empty:
                    raise TimeoutError('No reply from Shepherd to {} in time'.format(address))
                if status != 'started':
                    break
                # A long action: its second reply says when it finished
                deadline = time.time() + (timeout if timeout is not None else default_long_timeout)
        finally:
            with self._pending_lock:
                self._pending_actions.pop(request_id, None)
        if status != 'ok':
            if isinstance(error, Exception):
                raise error
            raise ShepherdActionError('{}: {}'.format(address, error or status))
        return result

    def action_result_received(self, request_id, status, error, result_json):
        with self._pending_lock:
            pending = self._pending_actions.get(request_id)
        if pending is None:
            return
        try:
            result = json.loads(result_json) if result_json.strip() else {}
        except ValueError:
            result = {}
        pending.replies.put((status, error, result))

    def fail_pending_actions(self, text):
        """Wakes the actions waiting for a result with an error (the connection was lost)."""
        with self._pending_lock:
            pending_actions = list(self._pending_actions.values())
        for pending in pending_actions:
            pending.replies.put(('error', ShepherdConnectionError(text), None))

    def app_has_started(self):
        self.last_update_id = -1
        self.full_state_requested = False
        self.should_request_full_state = True

    def app_connection_lost(self):
        # Maybe subclasses want to do something with that...
        pass

    def app_may_be_down(self):
        return not self.ws_connection_ok  # Consider app down if no active WS connection

    def request_full_state(self):
        if ((time.time() - self.last_time_full_state_requested) > self.full_state_request_timeout):
            # If full state has not returned for a while, ask again
            self.full_state_requested = False

        if not self.full_state_requested and not self.app_may_be_down():
            if self.verbose_level >= 2:
                print('* Requesting full state')
            self.full_state_requested = True
            self.last_time_full_state_requested = time.time()
            self.send_msg_to_app('/get_state', ["full"])

    def set_full_state(self, update_id, full_state_raw):
        if self.verbose_level >= 2:
            print("Receiving full state with update id {}".format(update_id))
        if full_state_raw.startswith('<?xml'):
            full_state_raw = full_state_raw[full_state_raw.find('?>') + 2:]
        full_state = ElementTree.fromstring(full_state_raw.strip())
        self.full_state_requested = False
        self.should_request_full_state = False
        self.on_full_state_received(full_state)

    def apply_update(self, update_id, update_type, update_data):
        if self.verbose_level >= 2:
            print("Applying state update {} - {}".format(update_id, update_type))
        self.on_state_update(update_type, update_data)

        # Check if update ID is correct and trigger request of full state if there are possible sync errors
        if self.last_update_id != -1 and self.last_update_id + 1 != update_id:
            if self.verbose_level >= 2:
                print('WARNING: last_update_id does not match with received update ({} vs {})'
                      .format(self.last_update_id + 1, update_id))
            self.should_request_full_state = True
        self.last_update_id = update_id
    
    def on_state_update(self, update_type, update_data):
        pass

    def handle_ws_message(self, message):
        """Handles a message from the backend (as received by the WebSocket connection)."""
        ws_on_message(None, message, self)

    def on_full_state_received(self, full_state):
        """full_state: the STATE element (xml.etree.ElementTree)"""
        pass

