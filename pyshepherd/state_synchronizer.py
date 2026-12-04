import asyncio
import ssl
import threading
import time
import traceback
import xml.etree.ElementTree as ElementTree


state_request_hz = 10  # Only used to check if request for full state should be sent
ss_instance = None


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

        if not connect:
            return

        if ws_port is None:
            raise Exception('Web sockets port not properly configured')

        if self.verbose_level >= 1:
            print('* Using WebSockets to communicate with app')

            # Start websockets client to handle communication with app
        WSConnectionThread(ws_port, self, host=ws_host).start()

        # Start Thread to request state to app
        # This thread will request the full state if self.should_request_full_state is set to True
        # (which by default is false)
        RequestStateThread(self).start()
        self.should_request_full_state = True

    def disconnect(self):
        """Closes the connection to Shepherd (and stops its threads)."""
        self.disconnected = True
        if self.ws_connection is not None:
            self.ws_connection.close()

    def send_msg_to_app(self, address, values):
        if self.ws_connection is not None and self.ws_connection_ok:
            self.ws_connection.send(address + ':' + ';'.join([str(value) for value in values]))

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

