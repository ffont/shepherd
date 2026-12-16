from __future__ import annotations

import json
import re
import threading
import time
import xml.etree.ElementTree as ElementTree

from typing import Optional, List, TYPE_CHECKING

from .state_synchronizer import StateSynchronizer, ShepherdActionError, ShepherdConnectionError, default_long_timeout

if TYPE_CHECKING:
    import mido

verbose_level = 0


parameters_data = {
    'allowaftertouchmessages': (bool, "allow_aftertouch_messages"),
    'allowchannelpressuremessages': (bool, "allow_channel_pressure_messages"),
    'allowcontrollermessages': (bool, "allow_controller_messages"),
    'allowedmidiinputchannel': (int, "allowed_midi_input_channel"),
    'allownotemessages': (bool, "allow_note_messages"),
    'allowpitchbendmessages': (bool, "allow_pitchbend_messages"),
    'audioattribution': (str, "audio_attribution"),  # Audio clips: the sound's author and license (Freesound)
    'audiobpm': (float, "audio_bpm"),  # Audio clips: the tempo of the audio
    'audiofile': (str, "audio_file"),  # Audio clips: the file the clip plays
    'audiofollowtempo': (bool, "audio_follow_tempo"),  # Audio clips: stretched by audio_bpm / the clip's tempo
    'audiofreesoundid': (int, "audio_freesound_id"),
    'audiogain': (float, "audio_gain"),  # dB
    'audioinput': (str, "audio_input"),  # Track audio: "" (the device's), "none", "1", "1-2"..., "track:<uuid>"
    'audioinputchannels': (str, "audio_input_channels"),
    'audiopitch': (float, "audio_pitch"),  # Semitones
    'audiorecordmode': (str, "audio_record_mode"),  # Audio tracks: "replace" or "overdub"
    'audiospeed': (float, "audio_speed"),
    'audiostart': (float, "audio_start"),
    'audiostretch': (float, "audio_stretch"),  # 2: twice as long
    'barcount': (int, "bar_count"),
    'bypassed': (bool, "bypassed"),  # Audio effects
    'bpm': (float, "bpm"),
    'bpmmultiplier': (float, "bpm_multiplier"),
    'chance': (float, "chance"),
    'cliplengthinbeats': (float, "clip_length_in_beats"),  # With polymeter: the length of the rows without their own
    'controlchangemapping': (str, "control_change_mapping"),
    'controlchangemessagesarerelative': (bool, "control_change_messages_are_relative"),
    'controller': (str, "controller"),  # Automation lanes (type 2): "cc<number>", "pitchBend" or "channelPressure"
    'countinplayheadpositioninbeats': (float, "count_in_playhead_position_in_beats"),
    'currentquantizationstep': (float, "current_quantization_step"),
    'cyclelengthinbeats': (float, "cycle_length_in_beats"),  # Polymeter (read-only): when all rows line up again
    'datalocation': (str, "data_location"),
    'sessionfile': (str, "session_file"),  # The current session's file ("" if it was never saved)
    'doingcountin': (bool, "doing_count_in"),
    'duration': (float, "duration"),
    'editorview': (str, "editor_view"),
    'effecttype': (str, "effect_type"),  # A built-in effect ID or "plugin".
    'eventmidibytes': (str, "midi_bytes"),
    'fixedlengthrecordingbars': (int, "fixed_length_recording_bars"),
    'fixedvelocity': (int, "fixed_velocity"),  # -1: off, else the velocity (1-127)
    'freezing': (bool, "freezing"),
    'frozenaudiofile': (str, "frozen_audio_file"),
    'frozenbpm': (float, "frozen_bpm"),  # The clip's tempo when it was frozen (its audio follows the tempo)
    'gain': (float, "gain"),  # Track audio: dB
    'glide': (str, "glide"),  # Note expression curve: "time:value time:value ..." (beats from the note start, semitones)
    'outputhardwaredevicename': (str, "output_hardware_device_name"),
    'pan': (float, "pan"),  # -1 (left) to 1 (right)
    'parameterpage': (int, "parameter_page"),
    'plugindescription': (str, "plugin_description"),  # XML
    'pluginstate': (str, "plugin_state"),  # Base64
    'inputmonitoring': (bool, "input_monitoring"),
    'instrumentmpe': (bool, "instrument_mpe"),
    'keyboardlayout': (str, "keyboard_layout"),
    'masterknobnames': (str, "master_knob_names"),  # "|"-separated ("": the parameter's name)
    'masterknobs': (str, "master_knobs"),  # The parameters of the 8 knobs at the top, "|"-separated
    'masterknobssource': (str, "master_knobs_source"),
    'modulators': (str, "modulators"),  # The track's modulators (JSON, see TrackAudio.get_modulators)
    'mastergain': (float, "master_gain"),  # Session: dB
    'mastereffects': (str, "master_effects"),  # Session: JSON, the master EQ and limiter (see Session.master_effect)
    'meter': (int, "meter"),
    'metronomeon': (bool, "metronome_on"),
    'metronomevolume': (float, "metronome_volume"),  # Session: dB
    'midiccparametervalueslist': (str, "midi_cc_parameter_values_list"),
    'midichannel': (int, "midi_channel"),
    'mididevicename': (str, "midi_device_name"),
    'midiinputdevicename': (str, "midi_input_device_name"),
    'maxcliplengthinbeats': (float, "max_clip_length_in_beats"),  # Polymeter: the clip's length at most (default 64 bars)
    'midinote': (int, "midi_note"),
    'note': (int, "note"),  # A row's note (STEP_ROW_LENGTH)
    'polymeter': (bool, "polymeter"),  # Each row of the step sequencer loops at its own length
    'polymeterlengthinbeats': (float, "polymeter_length_in_beats"),  # Polymeter (read-only): the length the clip plays
    'midioutputdevicename': (str, "midi_output_device_name"),
    'midivelocity': (float, "midi_velocity"),  # . 0.0-1.0
    'mpe': (bool, "mpe"),
    'mpememberchannels': (int, "mpe_member_channels"),
    'mute': (bool, "mute"),
    'name': (str, "name"),
    'notesmapping': (str, "notes_mapping"),
    'notesmonitoringdevicename': (str, "notes_monitoring_device_name"),
    'playheadpositioninbeats': (float, "playhead_position_in_beats"),
    'playing': (bool, "playing"),
    'points': (str, "points"),  # Automation lane curve: "time:value time:value ..." (beats from the clip start)
    'preset': (int, "preset"),  # Built-in effects: the preset chosen last
    'userpreset': (str, "user_preset"),  # Instrument (TRACK_AUDIO) or effect: the user preset chosen last (its name)
    'presetmodified': (bool, "preset_modified"),  # Instrument (TRACK_AUDIO) or effect: a control changed since its preset was chosen
    'pressure': (str, "pressure"),  # Note expression curve (0.0-1.0)
    'recordautomationenabled': (bool, "record_automation_enabled"),
    'recording': (bool, "recording"),
    'renderedendtimestamp': (float, "rendered_end_timestamp"),
    'renderedstarttimestamp': (float, "rendered_start_timestamp"),
    'renderwithinternalsynth': (bool, "render_with_internal_synth"),
    'scenelengths': (str, "scene_lengths"),
    'scenenames': (str, "scene_names"),
    'shouldtoggleisplaying': (bool, "should_toggle_is_playing"),
    'shownparameters': (str, "shown_parameters"),
    'shortname': (str, "short_name"),
    'slide': (str, "slide"),  # Note expression curve (0.0-1.0, 0.5 neutral)
    'solo': (bool, "solo"),
    'source': (str, "source"),  # Track audio: "none", "device", "plugin" or "audio" (audio clips)
    'stepbasenote': (int, "step_base_note"),
    'steps': (int, "steps"),  # A row's length (STEP_ROW_LENGTH)
    'stepdrumnames': (str, "step_drum_names"),
    'steprownames': (str, "step_row_names"),  # "notes", "numbers" or "drums"
    'steppluginnames': (str, "step_plugin_names"),
    'generatorautoapply': (str, "generator_auto_apply"),
    'steprows': (str, "step_rows"),
    'stepsize': (float, "step_size"),
    'timestamp': (float, "timestamp"),
    'type': (int, "type"),  # SequenceEventType {midi=0, note=1, automation=2} or HardwareDeviceType {input=0, output=1}
    'utime': (float, "utime"),
    'uuid': (str, "uuid"),
    'version': (str, "version"),
    'willplayat': (float, "will_play_at"),
    'willstartrecordingat': (float, "will_start_recording_at"),
    'willstopat': (float, "will_stop_at"),
    'willstoprecordingat': (float, "will_stop_recording_at"),
    'wrapeventsacrosscliploop': (bool, "wrap_events_across_clip_loop"),
}


def get_attr_type(attr_raw_name):
    return parameters_data.get(attr_raw_name.lower(), [None, None])[0]


def modified_prop_name(attr_raw_name):
    """The Python name of a property of the backend's state: the one in parameters_data, or, for a property it
    doesn't list (e.g. properties newer than this file), the name
    in snake_case ("audioGain" -> "audio_gain")."""
    known = parameters_data.get(attr_raw_name.lower())
    if known is not None:
        return known[1]
    return re.sub(r'(?<=[a-z0-9])([A-Z])', r'_\1', attr_raw_name).lower()


def backend_value_to_python_value(attr_raw_name, value):
    """The value of a property (a string in the backend's state) as its type (str for properties not in
    parameters_data)."""
    attr_type = get_attr_type(attr_raw_name)
    if value == '' and attr_type in (float, int):
        return attr_type(0)  # A number cleared (e.g. frozenBpm when the clip is unfrozen)
    try:
        if attr_type == float:
            return float(value)
        elif attr_type == int:
            return int(float(value))
        elif attr_type == bool:
            return value in ('1', 'true', 'True')
        else:
            return value
    except (TypeError, ValueError):
        if verbose_level >= 1:
            print('WARNING: unexpected value {!r} for attribute {}'.format(value, attr_raw_name))
        return value


def parse_xml(xml_string) -> ElementTree.Element:
    """An element of the backend's state (as XML) parsed."""
    if xml_string.startswith('<?xml'):
        xml_string = xml_string[xml_string.find('?>') + 2:]
    return ElementTree.fromstring(xml_string.strip())


class StaleObjectError(Exception):
    """An object of a session that is no longer loaded (after Session.new or Session.load): use the new session's."""


def _curve_text(points):
    """A curve's points [(time, value), ...] as the backend stores them: "time:value time:value"."""
    return ' '.join('{}:{}'.format(float(time), float(value)) for time, value in points)


def _plugin_identifier(plugin):
    """A plugin's identifier: from a plugin dict (State.get_plugins), or the string (an identifier or a name)."""
    return plugin['identifier'] if isinstance(plugin, dict) else str(plugin)


class BaseShepherdClass(object):
    """The objects of Shepherd's state. Their methods that send an action wait for Shepherd's reply (see
    StateSynchronizer.send_msg_to_app): when they return, the local state shows the change, methods that create
    something return it, and a failed action raises ShepherdActionError. wait=False sends without waiting (returns
    None), e.g. for parameters moved many times a second. Methods called from a callback (on_state_update_received...)
    don't wait: do the work in ShepherdBackendControllerApp.main."""

    _parent = None
    _stale = False
    uuid: str

    def __init__(self, element, shepherd_backend_interface, parent=None):
        # Set parent
        self._parent = parent

        # Set state synchronizer (will be used to be able to send messages to backend)
        self.shepherd_backend_interface = shepherd_backend_interface

        # Set initial attributes (the element's properties: an ElementTree element, or anything with .attrs)
        attributes = element.attrib if hasattr(element, 'attrib') else element.attrs
        for attr_name, value in attributes.items():
            self._set_property(attr_name, value)

    def _set_property(self, attr_raw_name, value):
        """Sets a property as received from the backend (its name in the backend and its value as a string); returns
        its Python name."""
        name = modified_prop_name(attr_raw_name)
        setattr(self, name, backend_value_to_python_value(attr_raw_name, value))
        return name
    
    def _send_msg_to_app(self, address, values, wait=True, timeout=None):
        if self._stale:
            raise StaleObjectError('{} belongs to a session that is no longer loaded'.format(type(self).__name__))
        return self.shepherd_backend_interface.send_msg_to_app(address, values, wait=wait, timeout=timeout)

    def _element_from_result(self, result, key):
        """The object a result names (e.g. the new event of {'event': '<uuid>'}), None without one."""
        if not result or not result.get(key):
            return None
        return self.shepherd_backend_interface.elements_uuids_map.get(result[key])

    def render_object_attributes(self, num_spaces_offset=0):
        text = ''
        for attr_name in dir(self):
            try:
                if not attr_name.startswith('_') \
                        and not callable(getattr(self, attr_name)) \
                        and not type(getattr(self, attr_name)) == list \
                        and not attr_name.startswith('_') \
                        and attr_name != 'shepherd_backend_interface' \
                        and attr_name != 'track' \
                        and attr_name != 'clip' \
                        and attr_name != 'state' \
                        and attr_name != 'session' \
                        and attr_name != 'audio':

                        text += '{}{}: {}\n'.format(' ' * num_spaces_offset, attr_name, getattr(self, attr_name))
            except AttributeError:
                pass
        return text


INFO_NODE_TYPES = ('AUDIO_DEVICE', 'MIDI_PORTS', 'DEVICE_DEFINITIONS', 'PLUGINS', 'RECORDING')


class InfoNode(BaseShepherdClass):
    """A read-only node of the state, outside the session (AUDIO_DEVICE, MIDI_PORTS, DEVICE_DEFINITIONS, PLUGINS): what
    can be chosen. Its properties are JSON (see the State methods that read them, e.g. State.get_audio_devices)."""

    def __init__(self, element, shepherd_backend_interface, parent=None):
        self._raw = dict(element.attrib)
        super().__init__(element, shepherd_backend_interface, parent=parent)
        self.uuid = None

    def _set_property(self, attr_raw_name, value):
        self._raw[attr_raw_name] = value
        return super()._set_property(attr_raw_name, value)

    def get(self, name, default=None):
        """A property's value, parsed from its JSON."""
        try:
            return json.loads(self._raw[name])
        except (KeyError, ValueError):
            return default


class State(BaseShepherdClass):
    """Shepherd's state: the hardware devices, the loaded session (session) and the read-only nodes of what can be
    chosen (audio devices, MIDI ports, device definitions, plugins, the session recording). It is kept in sync with
    Shepherd: ShepherdBackendControllerApp.state."""
    hardware_devices: List[HardwareDevice] = []
    session: Optional[Session] = None
    info_nodes: dict = {}  # The read-only nodes (InfoNode) by type

    data_location: str
    session_file: str
    notes_monitoring_device_name: str
    render_with_internal_synth: str
    version: str

    def __init__(self, *args, **kwargs):
        self.hardware_devices = []
        self.info_nodes = {}
        super().__init__(*args, **kwargs)

    def _info(self, node_type, name, default=None):
        node = self.info_nodes.get(node_type)
        return node.get(name, default) if node is not None else default

    # What can be chosen (read-only nodes of the state, kept in sync)

    def get_audio_devices(self) -> dict:
        """The audio device: {'current': {'type', 'outputDevice', 'inputDevice', 'sampleRate', 'bufferSize',
        'outputChannels', 'inputChannels'}, 'types': [{'name', 'outputs': [names], 'inputs': [names]}], 'sampleRates',
        'bufferSizes' (of the current device), 'inputChannelNames', 'outputChannelNames'}."""
        return {name: self._info('AUDIO_DEVICE', name, default)
                for name, default in (('current', {}), ('types', []), ('sampleRates', []), ('bufferSizes', []),
                                      ('inputChannelNames', []), ('outputChannelNames', []))}

    def get_midi_ports(self, inputs=True, outputs=True) -> dict:
        """The MIDI ports: {'outputs': [{'name', 'identifier', 'used'}], 'inputs': [...]} ('used': a hardware device
        uses it)."""
        ports = {}
        if outputs:
            ports['outputs'] = self._info('MIDI_PORTS', 'outputs', [])
        if inputs:
            ports['inputs'] = self._info('MIDI_PORTS', 'inputs', [])
        return ports

    def get_device_definition_names(self) -> List[str]:
        """The saved device definitions (the names and CCs of a hardware device's controls)."""
        return self._info('DEVICE_DEFINITIONS', 'names', [])

    def get_device_definition_assignments(self) -> dict:
        """The definition chosen for each output device that has one ({device name: definition name}; '' for the
        generic CCs). Devices not listed use the definition named as their short name, if any."""
        return self._info('DEVICE_DEFINITIONS', 'assignments', {})

    def get_plugins(self, instruments=True, effects=True) -> List[dict]:
        """The installed plugins: [{'name', 'manufacturer', 'format', 'identifier', 'is_instrument'}]."""
        plugins = []
        for kind, wanted in (('instruments', instruments), ('effects', effects)):
            if wanted:
                plugins += [dict(plugin, is_instrument=kind == 'instruments') for plugin in self._info('PLUGINS', kind, [])]
        return plugins

    def find_plugin(self, name, instruments=True, effects=True) -> Optional[dict]:
        """The first plugin whose name contains the text (ignoring case), or None."""
        for plugin in self.get_plugins(instruments=instruments, effects=effects):
            if name.lower() in plugin['name'].lower():
                return plugin
        return None

    # Devices

    def set_hardware_devices(self, devices, renamed=None, wait=True):
        """Sets the whole list of hardware devices (hardwareDevices.json): dicts with 'type' ('output' or 'input'),
        'name', 'shortName', and the output's 'midiOutputDeviceName', 'midiChannel' or the input's
        'midiInputDeviceName', 'allowedMidiInputChannel'... (see the file). The devices are created again. Tracks keep
        their output device by short name; renamed: {old short name: new short name}."""
        data = {'devices': list(devices), 'renamed': dict(renamed or {})}
        return self._send_msg_to_app('/device/setHardwareDevices', [json.dumps(data)], wait=wait)

    def set_device_definition(self, device_name, definition_name, wait=True):
        """Chooses the definition of an output device's controls: a definition's name, '' (automatic: the one named as
        the device's short name) or '-' (the generic CCs)."""
        return self._send_msg_to_app('/device/setDefinitionChoice', [device_name, definition_name], wait=wait)

    def save_device_definition(self, definition, name, wait=True) -> Optional[str]:
        """Saves a device definition (the file's format: {'default_layout': 'lmelodic', 'midi_cc': [{'section': ...,
        'controls': [[name, cc], ...]}]}), over the one with that name if there is one. Returns its name."""
        result = self._send_msg_to_app('/device/saveDefinition', [name, json.dumps(definition)], wait=wait)
        return result.get('definition') if result else None

    def set_audio_device(self, wait=True, **setup):
        """Changes the audio device: type, output_device, input_device ('' for none), sample_rate, buffer_size,
        output_channels and input_channels (lists of channel indexes, from 0); what is not given stays. Returns the new
        setup (as get_audio_devices()['current']) once the device has restarted, and keeps it for the next launches."""
        names = {'type': 'type', 'output_device': 'outputDevice', 'input_device': 'inputDevice',
                 'sample_rate': 'sampleRate', 'buffer_size': 'bufferSize', 'output_channels': 'outputChannels',
                 'input_channels': 'inputChannels'}
        unknown = set(setup) - set(names) - set(names.values())
        if unknown:
            raise TypeError('Unknown audio settings: {}'.format(', '.join(sorted(unknown))))
        data = {names.get(key, key): value for key, value in setup.items()}
        return self._send_msg_to_app('/audio/setDevice', [json.dumps(data)], wait=wait, timeout=default_long_timeout)

    # Session recording: the mix (and, with multitrack, each track) to WAV files while the transport plays

    def get_session_recording(self) -> dict:
        """The session recording: {'status': 'off' | 'armed' | 'recording', 'folder', 'multitrack', 'last_files' (the
        files of the last recording, the mix first)}."""
        return {'status': self._info('RECORDING', 'status', 'off'), 'folder': self._info('RECORDING', 'folder', ''),
                'multitrack': bool(self._info('RECORDING', 'multitrack', False)),
                'last_files': self._info('RECORDING', 'lastFiles', [])}

    def set_session_recording_armed(self, armed=True, wait=True):
        """Arms the session recording: it records each time the transport plays, until it stops, in a new file
        ("YYYYMMDD-HHMM <session name>.wav"). Disarming stops a recording."""
        return self._send_msg_to_app('/recording/arm', [1 if armed else 0], wait=wait)

    def set_session_recording_folder(self, folder='', wait=True):
        """Where the recordings go (an absolute path; '' for the default: "recordings" in the session's folder, or in
        the data location for a session not saved yet)."""
        return self._send_msg_to_app('/recording/setFolder', [folder], wait=wait)

    def set_session_recording_multitrack(self, multitrack=True, wait=True):
        """With multitrack, each track is recorded too ("<name>-<track name>.wav"), except tracks that were completely
        silent."""
        return self._send_msg_to_app('/recording/setMultitrack', [1 if multitrack else 0], wait=wait)

    def _add_hardware_device(self, hardware_device: HardwareDevice, position=None):
        # Note this method adds a HardwareDevice object in the local State object but does not create a hardware
        # device in the backend
        if position is None:
            self.hardware_devices.append(hardware_device)
        else:
            self.hardware_devices.insert(position, hardware_device)

    def _remove_hardware_device_with_uuid(self, hardware_device_uuid):
        # Note this method removes a HardwareDevice object from the local State object but does not remove a
        # hardware device from the backend
        self.hardware_devices = [hardware_device for hardware_device in self.hardware_devices
                                 if hardware_device.uuid != hardware_device_uuid]

    def render(self, include_attributes=False):
        """The state as an indented text (for debugging): the session's tracks, clips and events, and the devices."""
        text = 'SHEPHERD BACKEND STATE\n'
        if include_attributes:
            text += self.render_object_attributes()

        if self.session is not None:
            text += '* SESSION {} ({})\n'.format(self.session.name, self.session.uuid)
            if include_attributes:
                text += self.session.render_object_attributes(num_spaces_offset=2)
            for track in self.session.tracks:
                text += '  * TRACK {} ({})\n'.format(track.name, track.uuid)
                if include_attributes:
                    text += track.render_object_attributes(num_spaces_offset=4)
                if track.audio is not None:
                    text += '    * TRACK_AUDIO {}\n'.format(getattr(track.audio, 'source', ''))
                    if include_attributes:
                        text += track.audio.render_object_attributes(num_spaces_offset=6)
                    for effect in track.audio.effects:
                        text += '      * AUDIO_EFFECT {} ({})\n'.format(getattr(effect, 'effect_type', ''),
                                                                      effect.uuid)
                        if include_attributes:
                            text += effect.render_object_attributes(num_spaces_offset=8)
                for clip in track.clips:
                    text += '    * CLIP {} ({}) {}\n'.format(clip.name, clip.uuid, clip.get_status())
                    if include_attributes:
                        text += clip.render_object_attributes(num_spaces_offset=6)
                    for sequence_event in clip.sequence_events:
                        text += '      * SEQUENCE_EVENT {}\n'.format(sequence_event.uuid)
                        if include_attributes:
                            text += sequence_event.render_object_attributes(num_spaces_offset=8)

        if self.hardware_devices:
            text += '* HARDWARE DEVICES ({})\n'.format(len(self.hardware_devices))
            for hardware_device in self.hardware_devices:
                text += '  * HARDWARE_DEVICE {} ({})\n'.format(hardware_device.name, hardware_device.uuid)
                if include_attributes:
                    text += hardware_device.render_object_attributes(num_spaces_offset=4)
        return text

    def send_controller_ready_message_to_backend(self):
        """Tells Shepherd a controller has started (it connects to the MIDI inputs again)."""
        self._send_msg_to_app('/shepherdControllerReady', [], wait=False)

    def get_input_hardware_device_by_name(self, hardware_device_name):
        """The input hardware device with that name or short name, or None."""
        for hardware_device in self.hardware_devices:
            if hardware_device.name == hardware_device_name or hardware_device.short_name == hardware_device_name \
                    and hardware_device.type == 0:
                return hardware_device
        return None

    def get_output_hardware_device_by_name(self, hardware_device_name) -> Optional[HardwareDevice]:
        """The output hardware device with that name or short name, or None."""
        for hardware_device in self.hardware_devices:
            if hardware_device.name == hardware_device_name or hardware_device.short_name == hardware_device_name \
                    and hardware_device.type == 1:
                return hardware_device
        return None
    
    def get_available_output_hardware_device_names(self) -> List[str]:
        """The short names of the output hardware devices (what Track.set_output_hardware_device takes)."""
        return [device.short_name for device in self.hardware_devices if device.is_type_output()]

    def toggle_shepherd_backend_debug_synth(self, wait=True):
        """Turns the backend's internal debug synth on or off (builds without the native UI)."""
        return self._send_msg_to_app('/settings/debugSynthOnOff', [], wait=wait)


class Session(BaseShepherdClass):
    """The loaded session: its tracks (each with a clip per scene), tempo, meter, scenes and transport. Scenes are
    numbered from 0 (scene_number) and are the clips at the same index in every track."""
    tracks: List[Track] = []

    bar_count: int
    bpm: float
    count_in_playhead_position_in_beats: float
    doing_count_in: bool
    fixed_length_recording_bars: int
    fixed_velocity: int
    master_gain: float
    master_effects: str = ''  # (not in the state until one is set)
    meter: int
    metronome_on: bool
    metronome_volume: float = 0.0  # (not in the state until it is set)
    name: str
    playing: bool
    record_automation_enabled: bool
    scene_lengths: str
    scene_names: str
    version: str

    @property
    def state(self) -> State:
        """The State the session belongs to."""
        return self._parent

    def __init__(self, *args, **kwargs):
        self.tracks = []
        super().__init__(*args, **kwargs)

    def _add_track(self, track: Track, position=None):
        # Note this method adds a Track object in the local Session object but does not create a track in the backend
        if position is None:
            self.tracks.append(track)
        else:
            self.tracks.insert(position, track)

    def _remove_track_with_uuid(self, track_uuid):
        # Note this method removes a Track object from the local Session object but does not remove a track from
        # the backend
        self.tracks = [track for track in self.tracks if track.uuid != track_uuid]

    def get_track_by_idx(self, track_idx=None) -> Optional[Track]:
        """The track at that index (from 0), or None."""
        try:
            return self.tracks[track_idx]
        except Exception as e:
            if verbose_level >= 1:
                print('ERROR selecting track: {}'.format(e))
        return None

    def get_clip_by_idx(self, track_idx=None, clip_idx=None) -> Optional[Clip]:
        """The clip of a track (index from 0) at a scene (index from 0), or None."""
        try:
            return self.tracks[track_idx].clips[clip_idx]
        except Exception as e:
            if verbose_level >= 1:
                print('ERROR selecting track: {}'.format(e))
        return None

    def save(self, save_session_name, wait=True):
        """Saves the session in a folder with its name, in Shepherd's sessions folder (or that absolute path of its
        folder), with the audio files it uses; the session takes that name. Returns {'file': path of its .xml}."""
        return self._send_msg_to_app('/session/save', [save_session_name], wait=wait)

    def load(self, load_session_name, wait=True) -> Optional[Session]:
        """Loads a saved session (its name in the sessions folder, or the absolute path of its folder or its .xml)
        and returns it (None with wait=False). This session's objects become stale (their methods raise
        StaleObjectError)."""
        result = self._send_msg_to_app('/session/load', [load_session_name], wait=wait)
        return self.shepherd_backend_interface.wait_for_session(result)

    def new(self, num_tracks, num_scenes, wait=True) -> Optional[Session]:
        """Starts a new session and returns it (None with wait=False). This session's objects become stale."""
        result = self._send_msg_to_app('/session/new', [num_tracks, num_scenes], wait=wait)
        return self.shepherd_backend_interface.wait_for_session(result)

    def scene_play(self, scene_number, wait=True):
        """Plays the clips of a scene (and stops the other clips of their tracks), at the next bar if the transport
        plays. If the scene has a length, the next scene plays after it."""
        return self._send_msg_to_app('/scene/play', [scene_number], wait=wait)

    def scene_duplicate(self, scene_number, wait=True):
        """Copies a scene's clips (and its name and length) into a new scene after it."""
        return self._send_msg_to_app('/scene/duplicate', [scene_number], wait=wait)

    def get_num_scenes(self) -> int:
        """The number of scenes (the clips of each track)."""
        return len(self.tracks[0].clips) if self.tracks else 0

    def scene_add(self, position=None, wait=True) -> Optional[int]:
        """Adds an empty scene (at the end, or before the scene at that position); returns its number (None with
        wait=False)."""
        result = self._send_msg_to_app('/scene/add', [] if position is None else [position], wait=wait)
        return None if result is None else int(result.get('scene'))

    def scene_remove(self, scene_number, wait=True):
        """Removes a scene and its clips (not the last scene left: ShepherdActionError)."""
        return self._send_msg_to_app('/scene/remove', [scene_number], wait=wait)

    def scene_move(self, scene_number, new_position, wait=True):
        """Moves a scene (its clips, name and length) to another position."""
        return self._send_msg_to_app('/scene/move', [scene_number, new_position], wait=wait)

    def scene_set_length(self, scene_number, beats, wait=True):
        """A scene's length in beats (0: none). Played with scene_play, a scene with a length plays for that long from
        when it starts, then the next scene plays (after the last one, the clips stop)."""
        return self._send_msg_to_app('/scene/setLength', [scene_number, beats], wait=wait)

    def get_scene_lengths(self) -> List[float]:
        """The lengths of the scenes in beats (0: none); the list may be shorter than the number of scenes."""
        text = getattr(self, 'scene_lengths', '') or ''
        try:
            lengths = json.loads(text)
            return [float(length) for length in lengths] if isinstance(lengths, list) else []
        except ValueError:
            return []

    def get_scene_length(self, scene_number) -> float:
        """A scene's length in beats (0: none, it plays until another scene plays)."""
        lengths = self.get_scene_lengths()
        return lengths[scene_number] if 0 <= scene_number < len(lengths) else 0.0

    def play_stop(self, wait=True):
        """Starts the transport, or stops it if it is playing."""
        return self._send_msg_to_app('/transport/playStop', [], wait=wait)

    def play(self, wait=True):
        """Starts the transport (the playing clips and those cued to play start)."""
        return self._send_msg_to_app('/transport/play', [], wait=wait)

    def stop(self, wait=True):
        """Stops the transport."""
        return self._send_msg_to_app('/transport/stop', [], wait=wait)

    def metronome_on_off(self, wait=True):
        """Turns the metronome on or off."""
        return self._send_msg_to_app('/metronome/onOff', [], wait=wait)

    def set_metronome_volume(self, decibels, wait=True):
        """The metronome's volume in dB (-60: silent, up to +6; 0 by default). Not an undo step."""
        return self._send_msg_to_app('/metronome/setVolume', [decibels], wait=wait)

    def set_bpm(self, new_bpm, wait=True):
        """Sets the tempo (beats per minute)."""
        return self._send_msg_to_app('/transport/setBpm', [new_bpm], wait=wait)
    
    def set_meter(self, new_meter, wait=True):
        """Sets the meter (beats per bar; not during the count in)."""
        return self._send_msg_to_app('/transport/setMeter', [new_meter], wait=wait)

    def set_fix_length_recording_bars(self, new_fixed_length_recording_bars, wait=True):
        """The length (bars) of the clips recorded from empty (0: they record until stopped)."""
        return self._send_msg_to_app('/settings/fixedLength', [new_fixed_length_recording_bars], wait=wait)

    def set_fixed_velocity(self, velocity, wait=True):
        """The velocity (1-127) of the notes recorded or played from the inputs, -1 for their own."""
        return self._send_msg_to_app('/settings/fixedVelocity', [velocity], wait=wait)

    def undo(self, wait=True) -> Optional[bool]:
        """Undoes the last change of the session; returns whether there was one to undo."""
        result = self._send_msg_to_app('/session/undo', [], wait=wait)
        return None if result is None else bool(result.get('done'))

    def redo(self, wait=True) -> Optional[bool]:
        """Redoes the last undone edit of the session; returns whether there was one (None with wait=False)."""
        result = self._send_msg_to_app('/session/redo', [], wait=wait)
        return None if result is None else bool(result.get('done'))

    def get_scene_names(self) -> List[str]:
        """The names of the scenes ('' for one with the default name, "Scene <n>"); the list may be shorter than the
        number of scenes."""
        text = getattr(self, 'scene_names', '') or ''
        try:
            names = json.loads(text)
            return [str(name) for name in names] if isinstance(names, list) else []
        except ValueError:
            return text.split(',') if text else []

    def scene_set_name(self, scene_number, name, wait=True):
        """'' for the default name."""
        return self._send_msg_to_app('/scene/setName', [scene_number, name], wait=wait)

    def scene_copy(self, scene_number, wait=True):
        """Copies the clips of a scene (see scene_paste)."""
        return self._send_msg_to_app('/scene/copy', [scene_number], wait=wait)

    def scene_paste(self, scene_number, wait=True):
        """Pastes the clips copied with scene_copy into a scene. Clips that can't be pasted in their track (see
        Clip.paste) are left as they are (ShepherdActionError, after pasting the others)."""
        return self._send_msg_to_app('/scene/paste', [scene_number], wait=wait)

    def set_master_gain(self, decibels, wait=True):
        """The master volume (dB)."""
        return self._send_msg_to_app('/session/setMasterGain', [decibels], wait=wait)

    def set_master_effect(self, effect, parameter, value, wait=True):
        """A parameter of the master bus's EQ or limiter, on the tracks' mix: effect 'eq' (its parameters are the
        track EQ's: 'lowFreq', 'lowGain', 'lowQ', 'mid1Freq'... in Hz, dB) or 'limiter' ('threshold' in dB,
        'release' in ms); parameter 'on' (0 or 1) turns it on or off (both are off by default)."""
        return self._send_msg_to_app('/session/setMasterEffect', [effect, parameter, value], wait=wait)

    def master_effect(self, effect, parameter):
        """The value of a master effect's parameter (None if it was never set: its default)."""
        values = json.loads(self.master_effects) if self.master_effects else {}
        return values.get(effect, {}).get(parameter)

    def set_record_automation_on_off(self, wait=True):
        """Turns on or off the recording of parameter changes (knobs) as automation in the clips that record."""
        return self._send_msg_to_app('/settings/toggleRecordAutomation', [], wait=wait)
        

class Track(BaseShepherdClass):
    """A track of the session: its clips (one per scene), its MIDI output device, and its audio (audio: the
    instrument, mixer and effects)."""
    clips: List[Clip] = []
    audio: Optional[TrackAudio] = None  # The track's audio settings (instrument, gain, effects...)

    input_monitoring: bool
    name: str
    output_hardware_device_name: str

    @property
    def session(self) -> Session:
        """The Session the track belongs to."""
        return self._parent
    
    def __init__(self, *args, **kwargs):
        self.clips = []
        self.audio = None
        super().__init__(*args, **kwargs)

    def _add_clip(self, clip: Clip, position=None):
        # Note this method adds a Clip object in the local Trck object but does not create a clip in the backend
        if position is None:
            self.clips.append(clip)
        else:
            self.clips.insert(position, clip)

    def _remove_clip_with_uuid(self, clip_uuid):
        # Note this method removes a Clip object from the local Track object but does not remove a clip from the backend
        self.clips = [clip for clip in self.clips if clip.uuid != clip_uuid]

    def get_output_hardware_device(self) -> Optional[HardwareDevice]:
        """The track's output hardware device (where its MIDI goes), or None."""
        return self.session.state.get_output_hardware_device_by_name(self.output_hardware_device_name)

    def set_input_monitoring(self, enabled, wait=True):
        """Whether the notes played on the inputs go to the track's instrument or device (as for the selected track)."""
        return self._send_msg_to_app('/track/setInputMonitoring', [self.uuid, 1 if enabled else 0], wait=wait)

    def set_active_ui_notes_monitoring(self, wait=True):
        """Makes the track the one whose notes a controller shows as being played."""
        return self._send_msg_to_app('/track/setActiveUiNotesMonitoringTrack', [self.uuid], wait=wait)

    def set_output_hardware_device(self, device_name, wait=True):
        """Sends the track's MIDI to an output hardware device (its short name; '' for none)."""
        return self._send_msg_to_app('/track/setOutputHardwareDevice', [self.uuid, device_name], wait=wait)

    def set_name(self, name, wait=True):
        """Renames the track."""
        return self._send_msg_to_app('/track/setName', [self.uuid, name], wait=wait)

    def set_keyboard_layout(self, layout, wait=True):
        """The keyboard layout the track uses: 'keys' (piano), '4x4' (pads), 'grid', or '' (the last one used)."""
        return self._send_msg_to_app('/track/setKeyboardLayout', [self.uuid, layout or ''], wait=wait)

    # The track's audio (its instrument, mixer, parameters and effects: see Track.audio)

    def _track_action(self, address, values, wait=True):
        return self._send_msg_to_app(address, [self.uuid] + list(values), wait=wait)

    def set_source(self, source, wait=True):
        """What the track plays: 'none', 'device' (its MIDI output device), 'plugin' (its bundled instrument or
        plugin) or 'audio' (audio clips). Waits for the plugin to load with 'plugin'."""
        return self._track_action('/track/setSource', [source], wait=wait)

    def set_instrument(self, plugin, wait=True):
        """Plays an instrument plugin (its identifier, a plugin dict from State.get_plugins, or its name); waits until it
        has loaded (ShepherdActionError if it can't)."""
        return self._track_action('/track/setInstrument', [_plugin_identifier(plugin)], wait=wait)

    def set_instrument_mpe(self, enabled, wait=True):
        """Whether the instrument plugin gets the notes as MPE."""
        return self._track_action('/track/setInstrumentMpe', [1 if enabled else 0], wait=wait)

    def set_gain(self, decibels, wait=True):
        """The track's volume (dB)."""
        return self._track_action('/track/setGain', [decibels], wait=wait)

    def set_pan(self, pan, wait=True):
        """-1 (left) to 1 (right)."""
        return self._track_action('/track/setPan', [pan], wait=wait)

    def set_mute(self, muted, wait=True):
        """Mutes or unmutes the track."""
        return self._track_action('/track/setMute', [1 if muted else 0], wait=wait)

    def set_solo(self, soloed, wait=True):
        """Solos the track (only the soloed tracks are heard) or unsolos it."""
        return self._track_action('/track/setSolo', [1 if soloed else 0], wait=wait)

    def set_parameter(self, controller, value, wait=True):
        """Sets a parameter (value 0..1; recorded as automation if a clip of the track records). controller:
        'param:<index>' (the instrument, e.g. 'param:1'),
        'fx:<effect uuid>:<index or id>' (see AudioEffect.set_parameter) or 'cc:<n>' (the track's device)."""
        return self._track_action('/track/setParameter', [controller, value], wait=wait)

    def set_parameter_page(self, page, wait=True):
        """The page of 8 instrument plugin parameters shown (from 0)."""
        return self._track_action('/track/setParameterPage', ['', page], wait=wait)

    def set_plugin_program(self, program, wait=True):
        """Load an instrument preset (a plugin program or a bundled instrument's preset) by its zero-based index."""
        return self._track_action('/track/setPluginProgram', ['', program], wait=wait)

    def list_presets(self, timeout=None) -> List[str]:
        """The user presets of the instrument (saved in Shepherd's data folder, for every session)."""
        result = self._send_msg_to_app('/track/listPresets', [self.uuid, ''], wait=True, timeout=timeout)
        return result.get('presets', []) if result else []

    def save_preset(self, name, wait=True):
        """Saves the instrument's settings as a user preset (replacing one of that name)."""
        return self._send_msg_to_app('/track/savePreset', [self.uuid, ''] + [name], wait=wait)

    def load_preset(self, name, wait=True):
        """Loads a user preset into the instrument."""
        return self._send_msg_to_app('/track/loadPreset', [self.uuid, ''] + [name], wait=wait)

    def rename_preset(self, name, new_name, wait=True):
        """Renames a user preset of the instrument."""
        return self._send_msg_to_app('/track/renamePreset', [self.uuid, ''] + [name, new_name], wait=wait)

    def delete_preset(self, name, wait=True):
        """Deletes a user preset of the instrument."""
        return self._send_msg_to_app('/track/deletePreset', [self.uuid, ''] + [name], wait=wait)


    def add_effect(self, effect_type, plugin=None, wait=True, plugin_identifier=None) -> Optional[AudioEffect]:
        """Adds an effect at the end and returns it (None with wait=False): a built-in type ('filter', 'eq', 'delay',
        'reverb', 'drive', 'compressor', 'tape', 'stonefirecomp', 'baxandall', 'capacitor2', 'channel9',
        'debess', 'galactic', 'pressure5', 'srsly2', 'verbity') or 'plugin' with an effect plugin
        (identifier, plugin dict or name). Waits until a plugin has loaded.

        MIDI effects ('arpeggiator', 'harmonizer', 'chord', 'scale', 'echo', 'velocity', 'randomizer') change the
        track's notes before its instrument or device; they go after the other MIDI effects, before the audio ones."""
        plugin = plugin if plugin is not None else plugin_identifier
        values = [effect_type] if plugin is None else ['plugin', _plugin_identifier(plugin)]
        return self._element_from_result(self._track_action('/track/addEffect', values, wait=wait), 'effect')

    def set_modulator_type(self, slot, modulator_type, wait=True):
        """Sets the type of one of the track's 4 modulator slots (1 to 4): 'lfo', 'envelope', 'steps', 'random', 'notes', 'audio' (audio
        follower), or 'none' to
        clear it (its targets go back to their own values). Another type starts from its defaults and keeps the
        slot's targets."""
        return self._track_action('/track/setModulatorType', [slot, modulator_type], wait=wait)

    def set_modulator_parameter(self, slot, parameter, value, wait=True):
        """Sets a parameter of the modulator in a slot (1 to 4; set its type first), in its own units.
        LFO: 'shape' (0 sine, 1 triangle, 2 saw up, 3 saw down, 4 square, 5 random), 'sync' (0 Hz, 1 tempo),
        'rate' (with tempo: 0 8 bars, 1 4 bars, 2 2 bars, 3 1 bar, 4 1/2, 5 1/4, 6 1/4T, 7 1/8, 8 1/8T, 9 1/16, 10 1/16T,
        11 1/32), 'hz' (0.02..20), 'phase' (0..360 degrees), 'mode' (0 free, 1 restarts at each note, 2 one shot),
        'fade' (0..4000 ms, in after each note) and 'polarity' (0 bipolar, 1 unipolar).
        Envelope (started by the track's notes): 'attack', 'decay', 'release' (ms), 'sustain' (0..100 %) and
        'mode' (0 retrigger, 1 legato).
        Steps: 'steps' (1..16), 'rate' (as an LFO's), 'mode' (0 free: on the beat, 1 from each note), 'order'
        (0 forward, 1 backward, 2 ping-pong, 3 random), 'glide' (0..100 % of a step, from the value before),
        'polarity' (0 bipolar, 1 unipolar), the values 'step1'..'step16' (0..100 %) and their chances
        'chance1'..'chance16' (0..100 %; a step that doesn't play keeps the value before it).
        Random: 'sync', 'rate', 'hz' (as an LFO's), 'smooth' (0..100 % of a step), 'loop' (0 off, 1 1 bar, 2 2 bars,
        3 4 bars, 4 8 bars: the same values repeat, with tempo sync), 'seed' (0..99) and 'polarity'.
        Notes: 'source' (0 velocity, 1 pitch, 2 notes held, 8 is all), 'low' and 'high' (MIDI notes: the pitch
        range), 'smooth' (0..2000 ms), 'after' (0 hold the value after the notes end, 1 back to 0) and 'polarity'.
        Audio follower (always unipolar): 'algorithm' (0 envelope), 'track' (0 this track, the default, or a track number 1..16:
        the one followed, after its effects), 'attack' (0.1..500 ms), 'release' (1..2000 ms) and 'gain'
        (-24..24 dB; 0 at -48 dB, 1 at 0 dB)."""
        return self._track_action('/track/setModulatorParameter', [slot, parameter, value], wait=wait)

    def _modulation_key(self, controller, track):
        """A target's key: the controller (this track's), or 'track:<uuid>/<controller>' for another track's."""
        if track is None or track is self or getattr(track, 'uuid', track) == self.uuid:
            return controller
        return 'track:{}/{}'.format(getattr(track, 'uuid', track), controller)

    def set_modulation(self, slot, controller, depth, track=None, wait=True):
        """Makes the modulator in a slot (1 to 4) move a parameter (a controller, see set_parameter; an effect's
        on/off: 'fx:<uuid>:on'), by depth (-1..1 of the parameter's range), or changes its depth. A modulator has up
        to 8 targets. track: another track (a Track or its uuid) whose parameter it moves (the target is then
        'track:<uuid>/<controller>'); the modulators of several tracks that move a parameter add up."""
        return self._track_action('/track/setModulation', [slot, self._modulation_key(controller, track), depth], wait=wait)

    def remove_modulation(self, slot, controller, track=None, wait=True):
        """Stops the modulator in a slot moving a parameter (it goes back to its own value); track: as in
        set_modulation (or the controller as 'track:<uuid>/<controller>')."""
        return self._track_action('/track/removeModulation', [slot, self._modulation_key(controller, track)], wait=wait)

    def set_master_knob(self, knob, controller, wait=True):
        """Assigns a parameter (a controller, see set_parameter; '' for none) to one of the 8 knobs at the top (0..7)."""
        return self._track_action('/track/setMasterKnob', [knob, controller or ''], wait=wait)

    def set_master_knob_name(self, knob, name, wait=True):
        """The name shown for a knob at the top ('' for the parameter's)."""
        return self._track_action('/track/setMasterKnobName', [knob, name], wait=wait)

    def reset_master_knobs(self, controllers=None, wait=True):
        """Assigns the knobs at the top again: the first 8 parameters of the track, or these controllers."""
        return self._track_action('/track/resetMasterKnobs', ['|'.join(controllers or [])], wait=wait)

    def set_audio_input(self, channels, wait=True):
        """The audio input an audio track records: '' (its device's), 'none', '1' or '1-2' (channels from 1), or
        another track (a Track or 'track:<uuid>'; audio tracks only): what it plays after its effects, before its
        gain, pan and mute. A track can't record itself."""
        if hasattr(channels, 'uuid'):
            channels = 'track:' + channels.uuid
        return self._track_action('/track/setAudioInput', [channels], wait=wait)

    def set_audio_record_mode(self, mode, wait=True):
        """Recording over a clip's audio: 'replace' or 'overdub'."""
        return self._track_action('/track/setAudioRecordMode', [mode], wait=wait)


class Clip(BaseShepherdClass):
    """A clip: a slot of a track at a scene. It plays a sequence of events (notes, MIDI messages, automation lanes)
    looped at its length, or, in audio tracks, an audio file. sequence_events are its events."""
    sequence_events: List[SequenceEvent] = []
    step_row_lengths: List[StepRowLength] = []  # Polymeter: the rows with a length of their own

    # Polymeter (see set_polymeter)
    polymeter: bool
    max_clip_length_in_beats: float
    cycle_length_in_beats: float      # Read-only (only with polymeter on)
    polymeter_length_in_beats: float  # Read-only (only with polymeter on)

    # Audio clips (in tracks whose audio source is "audio")
    audio_attribution: str
    audio_bpm: float
    audio_file: str
    audio_follow_tempo: bool
    audio_freesound_id: int
    audio_gain: float
    audio_pitch: float
    audio_speed: float
    audio_start: float
    audio_stretch: float

    # Frozen clips (see freeze)
    frozen_audio_file: str
    frozen_bpm: float

    bpm_multiplier: float
    clip_length_in_beats: float
    current_quantization_step: float
    name: str
    playhead_position_in_beats: float
    playing: bool
    recording: bool
    will_play_at: float
    will_start_recording_at: float
    will_stop_at: float
    will_stop_recording_at: float
    wrap_events_across_clip_loop: bool

    @property
    def track(self) -> Track:
        """The Track the clip belongs to."""
        return self._parent

    def __init__(self, *args, **kwargs):
        self.sequence_events = []
        self.step_row_lengths = []
        super().__init__(*args, **kwargs)

    def _add_step_row_length(self, row: StepRowLength, position=None):
        if position is None:
            self.step_row_lengths.append(row)
        else:
            self.step_row_lengths.insert(position, row)

    def _remove_step_row_length_with_uuid(self, row_uuid):
        self.step_row_lengths = [row for row in self.step_row_lengths if row.uuid != row_uuid]

    def get_step_row_length(self, note) -> int:
        """Polymeter: the length in steps of a row (MIDI note) of the step sequencer, 0 if it has none of its own (it
        uses the clip's length)."""
        for row in self.step_row_lengths:
            if row.note == note:
                return row.steps
        return 0

    def get_length_played(self) -> float:
        """The length the clip plays and loops at (beats): with polymeter on, polymeter_length_in_beats."""
        if getattr(self, 'polymeter', False):
            return getattr(self, 'polymeter_length_in_beats', 0.0)
        return self.clip_length_in_beats

    def _add_sequence_event(self, sequence_event: SequenceEvent, position=None):
        # Note this method adds a SequenceEvent object in the local Clip object but does not create a sequence event
        # in the backend
        if position is None:
            self.sequence_events.append(sequence_event)
        else:
            self.sequence_events.insert(position, sequence_event)

    def _remove_sequence_event_with_uuid(self, sequence_event_uuid):
        # Note this method removes a SequenceEvent object from the local Clip object but does not remove a sequence
        # event from the backend
        self.sequence_events = [sequence_event for sequence_event in self.sequence_events
                                if sequence_event.uuid != sequence_event_uuid]

    def get_status(self) -> str:
        """The clip's status in short: '<play><record><empty>|<length>|<quantization>', with play p (playing), s
        (stopped), c (cued to play) or C (cued to stop), record r (recording), n (not), w (cued to record) or W (cued
        to stop recording), and empty E (empty) or e (not empty)."""
        CLIP_STATUS_PLAYING = "p"
        CLIP_STATUS_STOPPED = "s"
        CLIP_STATUS_CUED_TO_PLAY = "c"
        CLIP_STATUS_CUED_TO_STOP = "C"
        CLIP_STATUS_RECORDING = "r"
        CLIP_STATUS_CUED_TO_RECORD = "w"
        CLIP_STATUS_CUED_TO_STOP_RECORDING = "W"
        CLIP_STATUS_NO_RECORDING = "n"
        CLIP_STATUS_IS_EMPTY = "E"
        CLIP_STATUS_IS_NOT_EMPTY = "e"

        if self.will_start_recording_at >= 0.0:
            record_status = CLIP_STATUS_CUED_TO_RECORD
        elif self.will_stop_recording_at >= 0.0:
            record_status = CLIP_STATUS_CUED_TO_STOP_RECORDING
        elif self.recording:
            record_status = CLIP_STATUS_RECORDING
        else:
            record_status = CLIP_STATUS_NO_RECORDING

        if self.will_play_at >= 0.0:
            play_status = CLIP_STATUS_CUED_TO_PLAY
        elif self.will_stop_at >= 0.0:
            play_status = CLIP_STATUS_CUED_TO_STOP
        elif self.playing:
            play_status = CLIP_STATUS_PLAYING
        else:
            play_status = CLIP_STATUS_STOPPED
    
        if self.clip_length_in_beats == 0.0:
            empty_status = CLIP_STATUS_IS_EMPTY
        else:
            empty_status = CLIP_STATUS_IS_NOT_EMPTY
        return f'{play_status}{record_status}{empty_status}|{self.clip_length_in_beats:.3f}|{self.current_quantization_step}'

    def is_empty(self):
        """Whether the clip has no length (nothing recorded or written)."""
        return 'E' in self.get_status()

    def is_audio_clip(self):
        """Whether the clip plays an audio file."""
        return bool(getattr(self, 'audio_file', ''))

    def is_frozen(self):
        """Whether the clip is frozen (it plays its frozen audio, see freeze)."""
        return bool(getattr(self, 'frozen_audio_file', ''))

    def play_stop(self, wait=True):
        """Plays the clip, or stops it if it plays (cued to the next bar if the transport plays)."""
        return self._send_msg_to_app('/clip/playStop', [self.track.uuid, self.uuid], wait=wait)

    def play(self, wait=True):
        """Plays the clip (at the next bar if the transport plays; the other clips of the track stop)."""
        return self._send_msg_to_app('/clip/play', [self.track.uuid, self.uuid], wait=wait)

    def play_from(self, position, wait=True):
        """Plays the clip now from that position (in beats; restarts it if it is playing, starts the transport if it
        is stopped)."""
        return self._send_msg_to_app('/clip/playFrom', [self.track.uuid, self.uuid, position], wait=wait)

    def stop(self, wait=True):
        """Stops the clip (at the next bar if the transport plays)."""
        return self._send_msg_to_app('/clip/stop', [self.track.uuid, self.uuid], wait=wait)
    
    def record_on_off(self, wait=True):
        """Starts recording into the clip (from the inputs or, in audio tracks, the audio input), or stops it."""
        return self._send_msg_to_app('/clip/recordOnOff', [self.track.uuid, self.uuid], wait=wait)

    def clear(self, wait=True):
        """Removes the clip's events (or audio) and its length."""
        return self._send_msg_to_app('/clip/clear', [self.track.uuid, self.uuid], wait=wait)

    def double(self, wait=True):
        """Makes the clip twice as long, its notes repeated (not polymeter clips: ShepherdActionError)."""
        return self._send_msg_to_app('/clip/double', [self.track.uuid, self.uuid], wait=wait)

    def quantize(self, quantization_step, wait=True):
        """Plays the notes quantized to a step (in beats, e.g. 0.25 for sixteenths; 0 for none). The notes keep
        their times: it can be changed or undone later."""
        return self._send_msg_to_app('/clip/quantize', [self.track.uuid, self.uuid, quantization_step], wait=wait)

    def undo(self, wait=True):
        """Undoes the clip's last recording or change of its notes and length (its own history; see Session.undo for
        the session's)."""
        return self._send_msg_to_app('/clip/undo', [self.track.uuid, self.uuid], wait=wait)

    def set_length(self, new_length, wait=True):
        """Sets the clip's length (beats)."""
        return self._send_msg_to_app('/clip/setLength', [self.track.uuid, self.uuid, new_length], wait=wait)

    def set_bpm_multiplier(self, new_bpm_multiplier, wait=True):
        """Plays the clip faster or slower than the session's tempo (2: twice as fast)."""
        return self._send_msg_to_app('/clip/setBpmMultiplier', [self.track.uuid, self.uuid, new_bpm_multiplier], wait=wait)

    def _clip_action(self, address, values, wait=True, timeout=None):
        return self._send_msg_to_app(address, [self.track.uuid, self.uuid] + list(values), wait=wait, timeout=timeout)

    def freeze(self, wait=True):
        """Freezes the clip: plays it (and the transport) if needed and records one cycle of its instrument, which it
        plays from then on. Returns when it is frozen (as long as a cycle of the clip; ShepherdActionError if it is
        cancelled). Its tempo then is its frozen_bpm: when the tempo changes, its audio is stretched to it. While it is
        frozen, what would need it frozen again (its notes, length, quantization, double, record) can't be changed
        (ShepherdActionError); clear unfreezes it."""
        return self._clip_action('/clip/freeze', [], wait=wait)

    def unfreeze(self, wait=True):
        """The clip plays its MIDI again."""
        return self._clip_action('/clip/unfreeze', [], wait=wait)

    def cancel_freeze(self, wait=True):
        """Stops a freeze in progress (the clip keeps playing its MIDI)."""
        return self._clip_action('/clip/cancelFreeze', [], wait=wait)

    def spectral_stretch(self, factor, window_seconds=0.25, wait=True):
        """Render this audio clip into an empty slot on its track using Spectral Stretch.

        Factor is 2 to 128, and window_seconds is 0.02 to 1. Returns the new slot UUID as `clip`.
        """
        return self._clip_action('/clip/spectralStretch', [factor, window_seconds], wait=wait, timeout=600)

    def load_audio_file(self, path, attribution=None, wait=True):
        """Makes the clip play an audio file on the machine that runs Shepherd (copied to its audio folder; the track's
        source must be 'audio'). Returns when it has loaded. attribution: who made it, a text or a dict with
        'attribution' (text), 'freesoundId' and 'bpm' (the tempo of the audio; else it is the clip's tempo now)."""
        values = [path]
        if attribution:
            if not isinstance(attribution, dict):
                attribution = {'attribution': str(attribution)}
            names = {'audioAttribution': 'attribution', 'audioFreesoundId': 'freesoundId', 'audioBpm': 'bpm'}
            values.append(json.dumps({names.get(key, key): value for key, value in attribution.items()}))
        return self._clip_action('/clip/loadAudioFile', values, wait=wait)

    def set_property(self, name, value, wait=True):
        """Sets a setting of the clip: the step sequencer's (editorView 'roll' or 'steps', stepRows, stepBaseNote,
        stepSize in beats, stepRowNames, stepPluginNames, stepDrumNames, generatorAutoApply, polymeter, maxClipLengthInBeats) or an audio clip's (audioGain dB, audioSpeed, audioStretch, audioPitch in
        semitones, audioStart in seconds, audioBpm, audioFollowTempo)."""
        if isinstance(value, bool):
            value = 1 if value else 0
        return self._clip_action('/clip/setProperty', [name, value], wait=wait)

    def set_audio_bpm(self, bpm, wait=True):
        """Audio clips: the tempo of their audio (see set_audio_follow_tempo). While the clip follows the tempo, its
        length changes so that it plays the same part of the audio."""
        return self.set_property('audioBpm', bpm, wait=wait)

    def set_audio_follow_tempo(self, follow, wait=True):
        """Audio clips: their audio is stretched by audio_bpm / the clip's tempo (True), so that it follows the tempo
        (a bar of a loop stays a bar at any tempo). The clip's length changes so that it plays the same part of the
        audio."""
        return self.set_property('audioFollowTempo', bool(follow), wait=wait)

    def set_step_view(self, steps, wait=True):
        """Shows the clip in the step sequencer (True) or the piano roll."""
        return self.set_property('editorView', 'steps' if steps else 'roll', wait=wait)

    def set_step_rows(self, rows, wait=True):
        """The number of rows (notes) of the step sequencer."""
        return self.set_property('stepRows', rows, wait=wait)

    def set_step_base_note(self, note, wait=True):
        """The MIDI note of the step sequencer's lowest row."""
        return self.set_property('stepBaseNote', note, wait=wait)

    def set_step_size(self, beats, wait=True):
        """The length of a step of the step sequencer (beats, e.g. 0.25)."""
        return self.set_property('stepSize', beats, wait=wait)

    def set_step_drum_names(self, enabled, wait=True):
        """Whether the step sequencer names its rows as General MIDI drums (or note names); see set_step_row_names."""
        return self.set_property('stepRowNames', 'drums' if enabled else 'notes', wait=wait)

    def set_step_row_names(self, names, wait=True):
        """How the step sequencer names its rows: 'notes' (C1...), 'numbers' (MIDI note numbers) or 'drums' (General MIDI
        drums, note names for the others). Clips without it follow stepDrumNames (drums by default)."""
        return self.set_property('stepRowNames', names, wait=wait)

    def set_step_plugin_names(self, enabled, wait=True):
        """Whether the rows take the names the track's instrument gives its notes, when it has them (Macro Drums: its
        pads' models), before the row names (on by default)."""
        return self.set_property('stepPluginNames', bool(enabled), wait=wait)

    def set_generator_auto_apply(self, on, wait=True):
        """Whether the clip editor's generator makes a new sequence as soon as one of its parameters changes (off: only
        when Generate is pressed)."""
        return self.set_property('generatorAutoApply', bool(on), wait=wait)

    def set_polymeter(self, on, wait=True):
        """Polymeter: each row of the step sequencer loops at its own length (see set_step_row_length), and the clip
        loops when they all line up again (cycle_length_in_beats), or at max_clip_length_in_beats if that is shorter.
        Off, the clip plays as any other clip (its row lengths are kept)."""
        return self.set_property('polymeter', bool(on), wait=wait)

    def set_max_clip_length(self, beats, wait=True):
        """Polymeter: the clip's length at most (it crops the cycle), above 0. Clips get 64 bars when polymeter is
        turned on without one."""
        return self.set_property('maxClipLengthInBeats', beats, wait=wait)

    def set_step_row_length(self, note, steps, wait=True):
        """Polymeter: the length in steps (of step_size) of a row (MIDI note) of the step sequencer. 0: none of its own
        (the row loops at the clip's length, clip_length_in_beats)."""
        return self._clip_action('/clip/setStepRowLength', [int(note), int(steps)], wait=wait)

    def copy(self, wait=True):
        """Copies the clip (see paste)."""
        return self._clip_action('/clip/copy', [], wait=wait)

    def paste(self, wait=True):
        """Pastes the clip copied with copy into this one. A note clip can't be pasted in an audio track, nor an audio
        clip in another track (ShepherdActionError), except a frozen note clip: its frozen audio is pasted as an audio
        clip (that follows the tempo). Empty clips are pasted anywhere."""
        return self._clip_action('/clip/paste', [], wait=wait)

    def copy_to(self, target_clip: Clip, wait=True):
        """Copies this clip into another (of any track, as paste), without changing what is copied."""
        return self._clip_action('/clip/copyTo', [target_clip.track.uuid, target_clip.uuid], wait=wait)

    def add_automation_lane(self, controller, points, wait=True) -> Optional[SequenceEvent]:
        """Adds an automation lane of a controller ('cc<n>', 'pitchBend', 'channelPressure', or a parameter of the
        track, e.g. 'param:1') with its points [(beats from the clip's start, value), ...]; returns it."""
        result = self.edit_sequence({
            'action': 'addEvent',
            'eventData': {'type': 2, 'timestamp': 0.0, 'controller': controller, 'points': _curve_text(points)},
        }, wait=wait)
        return self._element_from_result(result, 'event')

    def set_sequence(self, new_sequence, wait=True):
        """new_sequence must be passed as a dictionary with this form:
        {
            "clipLength": 6,
            "sequenceEvents": [
                {"type": 1, "midiNote": 79, "midiVelocity": 1.0, "timestamp": 0.29, "duration": 0.65, ...},
                {"type": 1, "midiNote": 73, "midiVelocity": 1.0, "timestamp": 2.99, "duration": 1.42, ...},
                {"type": 0, "eventMidiBytes": "73,21,56", "timestamp": 2.99, ...},  # type 0 = generic midi message
                ...
            ]
        }
        """
        return self._send_msg_to_app("/clip/setSequence", [self.track.uuid, self.uuid, json.dumps(new_sequence)], wait=wait)

    def edit_sequence(self, edit_sequence_data, wait=True):
        """edit_sequence_data should be a dictionary with this form:
        {
            "action": "removeEvent" | "removeEvents" | "editEvent" | "addEvent",  // One of these options
            "eventUUID":  "356cbbdjgf...", // Used by "removeEvent" and "editEvent" only
            "eventUUIDs":  ["356cbbdjgf...", ...], // Used by "removeEvents" only (several at once)
            "eventData": {
                "type": 1,
                "midiNote": 79,
                "midiVelocity": 1.0,
                ... // All the event properties that should be updated or "added" (in case of a new event)
        }
        Note that there are more specialized methods that will call "edit_sequence" and will have easier interface
        """
        return self._send_msg_to_app("/clip/editSequence", [self.track.uuid, self.uuid, json.dumps(edit_sequence_data)], wait=wait)

    def remove_sequence_event(self, event_uuid, wait=True):
        """Removes an event (by its uuid)."""
        return self.edit_sequence({
            'action': 'removeEvent',
            'eventUUID': event_uuid, 
        }, wait=wait)

    def remove_sequence_events(self, event_uuids, wait=True):
        """Removes several events at once (a single edit, undone at once)."""
        return self.edit_sequence({
            'action': 'removeEvents',
            'eventUUIDs': list(event_uuids),
        }, wait=wait)

    def add_sequence_note_event(self, midi_note: int, midi_velocity: float, timestamp: float, duration: float,
                                utime: float = 0.0, chance: float = 1.0, wait=True) -> Optional[SequenceEvent]:
        """Adds a note and returns it (None with wait=False)."""
        result = self.edit_sequence({
            'action': 'addEvent',
            'eventData': {
                'type': 1,  # type 1 = note event
                'midiNote': midi_note, 
                'midiVelocity': midi_velocity,  # 0.0 to 1.0 
                'timestamp': timestamp, 
                'duration': duration,
                'chance': chance,
                'utime': utime
            }, 
        }, wait=wait)
        return self._element_from_result(result, 'event')

    def add_sequence_midi_event(self, eventMidiBytes, timestamp, wait=True) -> Optional[SequenceEvent]:
        """Adds a MIDI message (its bytes as a text, e.g. '176,74,100') at a time (beats); returns the new event."""
        result = self.edit_sequence({
            'action': 'addEvent',
            'eventData': {
                'type': 0,  # type 0 = midi event
                'eventMidiBytes': eventMidiBytes,
                'timestamp': timestamp, 
            }, 
        }, wait=wait)
        return self._element_from_result(result, 'event')

    def edit_sequence_event(self, event_uuid, midi_note=None, midi_velocity=None, timestamp=None, duration=None,
                            midi_bytes=None, utime=None, chance=None, wait=True):
        """Changes an event's properties (only those given): a note's midi_note, midi_velocity (0..1), timestamp,
        duration, utime and chance (0..1), or a MIDI event's timestamp, utime and midi_bytes."""
        event_data = {}
        if midi_note is not None:
            event_data['midiNote'] = midi_note
        if midi_velocity is not None:
            event_data['midiVelocity'] = midi_velocity
        if timestamp is not None:
            event_data['timestamp'] = timestamp
        if duration is not None:
            event_data['duration'] = duration
        if midi_bytes is not None:
            event_data['eventMidiBytes'] = midi_bytes
        if utime is not None:
            event_data['utime'] = utime
        if chance is not None:
            event_data['chance'] = chance
        return self.edit_sequence({
            'action': 'editEvent',
            'eventUUID': event_uuid,
            'eventData': event_data, 
        }, wait=wait)


class StepRowLength(BaseShepherdClass):
    """Polymeter: the length of a row of a clip's step sequencer (STEP_ROW_LENGTH, a child of the clip). Set it with
    Clip.set_step_row_length."""

    note: int
    steps: int

    @property
    def clip(self) -> Clip:
        """The Clip the row belongs to."""
        return self._parent


class SequenceEvent(BaseShepherdClass):

    """An event of a clip: a note (type 1), a MIDI message (type 0) or an automation lane (type 2). Times are in
    beats from the start of the clip. utime: a small offset (in beats) from the timestamp, to play it off the grid."""
    chance: float
    duration: float
    midi_bytes: str
    midi_note: int
    midi_velocity: float
    rendered_end_timestamp: float
    rendered_start_timestamp: float
    timestamp: float
    type: int
    utime: float

    @property
    def clip(self) -> Clip:
        """The Clip the event belongs to."""
        return self._parent

    def is_type_note(self):
        """Whether the event is a note."""
        return self.type == 1

    def is_type_midi(self):
        """Whether the event is a MIDI message."""
        return self.type == 0

    def is_type_automation(self):
        """Whether the event is an automation lane."""
        return self.type == 2

    def set_timestamp(self, timestamp, wait=True):
        """Moves the event (beats from the start of the clip)."""
        return self.clip.edit_sequence_event(self.uuid, timestamp=timestamp, wait=wait)

    def set_utime(self, utime, wait=True):
        """The event's offset from its timestamp (beats)."""
        return self.clip.edit_sequence_event(self.uuid, utime=utime, wait=wait)

    def set_midi_note(self, midi_note, wait=True):
        """A note's MIDI note (0-127)."""
        if self.is_type_note():
            return self.clip.edit_sequence_event(self.uuid, midi_note=midi_note, wait=wait)

    def set_midi_velocity(self, midi_velocity, wait=True):
        """A note's velocity (0..1)."""
        if self.is_type_note():
            return self.clip.edit_sequence_event(self.uuid, midi_velocity=midi_velocity, wait=wait)

    def set_duration(self, duration, wait=True):
        """A note's duration (beats)."""
        if self.is_type_note():
            return self.clip.edit_sequence_event(self.uuid, duration=duration, wait=wait)

    def set_chance(self, chance, wait=True):
        """The probability (0..1) that a note plays each time."""
        if self.is_type_note():
            return self.clip.edit_sequence_event(self.uuid, chance=chance, wait=wait)

    def set_expression(self, dimension, points, wait=True):
        """A note's expression curve: dimension 'pressure' (0..1), 'slide' (0..1, 0.5 neutral) or 'glide' (semitones),
        points [(beats from the note's start, value), ...] (empty or None removes it)."""
        return self.clip.edit_sequence({'action': 'editEvent', 'eventUUID': self.uuid,
                                        'eventData': {dimension: _curve_text(points or [])}}, wait=wait)

    def set_points(self, points, wait=True):
        """The points of an automation lane: [(beats from the clip's start, value), ...]."""
        return self.clip.edit_sequence({'action': 'editEvent', 'eventUUID': self.uuid,
                                        'eventData': {'points': _curve_text(points)}}, wait=wait)

    def get_points(self, dimension='points'):
        """A curve as [(time, value), ...]: the lane's points, or a note's 'pressure', 'slide' or 'glide'."""
        text = getattr(self, dimension, '') or ''
        return [tuple(float(x) for x in point.split(':')) for point in str(text).split() if ':' in point]

    def set_midibytes(self, midi_bytes, wait=True):
        """A MIDI event's bytes, as a text (e.g. '176,74,100')."""
        if self.is_type_midi():
            return self.clip.edit_sequence_event(self.uuid, midi_bytes=midi_bytes, wait=wait)


class TrackAudio(BaseShepherdClass):
    """The audio settings of a track (TRACK_AUDIO in the backend's state): its instrument (source), gain, pan,
    mute and solo, the parameters of the 8 knobs at the top and its effects. It has no uuid of its own: it is found by its track's."""
    effects: List[AudioEffect] = []

    audio_input: str
    audio_record_mode: str
    gain: float
    instrument_mpe: bool
    master_knob_names: str
    master_knobs: str
    master_knobs_source: str
    modulators: str
    mute: bool
    preset_modified: bool
    user_preset: str
    pan: float
    parameter_page: int
    plugin_description: str
    plugin_state: str
    solo: bool
    source: str

    @property
    def track(self) -> Track:
        """The Track these settings belong to."""
        return self._parent

    def __init__(self, *args, **kwargs):
        self.effects = []
        super().__init__(*args, **kwargs)
        self.uuid = None

    def _add_effect(self, effect: AudioEffect, position=None):
        if position is None:
            self.effects.append(effect)
        else:
            self.effects.insert(position, effect)

    def _remove_effect_with_uuid(self, effect_uuid):
        self.effects = [effect for effect in self.effects if effect.uuid != effect_uuid]

    def get_master_knobs(self) -> List[str]:
        """The parameters assigned to the 8 knobs at the top ("" for a knob without one)."""
        return getattr(self, 'master_knobs', '').split('|') if getattr(self, 'master_knobs', '') else []

    def get_modulators(self) -> dict:
        """The track's modulators by slot ('1' to '4'; empty slots are missing): their type, the parameters set (the
        others have their defaults) and their targets: {'1': {'type': 'lfo', 'rate': 7, 'targets':
        {'fx:<uuid>:cutoff': 0.4}}}. See Track.set_modulator_type."""
        text = getattr(self, 'modulators', '')
        return json.loads(text) if text else {}

    def get_modulator_type(self, slot) -> str:
        """The type of a slot (1 to 4): 'lfo', 'envelope', 'steps', 'random', 'notes', 'audio', or 'none'."""
        return self.get_modulators().get(str(slot), {}).get('type', 'none')

    def get_modulations(self, slot) -> dict:
        """The targets (controllers) of the modulator in a slot (1 to 4) and their depths (-1..1)."""
        return self.get_modulators().get(str(slot), {}).get('targets', {})


class AudioEffect(BaseShepherdClass):
    """An effect of a track (AUDIO_EFFECT, a child of TRACK_AUDIO). The parameters of built-in effects are properties
    named by their ids."""

    bypassed: bool
    effect_type: str
    parameter_page: int
    plugin_description: str
    plugin_state: str
    preset: int
    preset_modified: bool
    user_preset: str

    @property
    def track_audio(self) -> TrackAudio:
        """The TrackAudio the effect belongs to."""
        return self._parent

    @property
    def track(self) -> Track:
        """The Track the effect belongs to."""
        return self._parent.track

    def _effect_action(self, address, values, wait=True):
        return self._send_msg_to_app(address, [self.track.uuid, self.uuid] + list(values), wait=wait)

    def remove(self, wait=True):
        """Removes the effect."""
        return self._effect_action('/track/removeEffect', [], wait=wait)

    def move(self, delta, wait=True):
        """Moves it delta places in the chain (-1: one earlier)."""
        return self._effect_action('/track/moveEffect', [delta], wait=wait)

    def set_bypassed(self, bypassed, wait=True):
        """Bypasses the effect (the audio goes through unchanged) or uses it again."""
        return self._effect_action('/track/setEffectBypassed', [1 if bypassed else 0], wait=wait)

    def set_parameter(self, parameter, value, wait=True):
        """Sets a parameter (value 0..1): a built-in effect's by its id (e.g. 'cutoff'), a plugin's by its index."""
        return self.track.set_parameter('fx:{}:{}'.format(self.uuid, parameter), value, wait=wait)

    def set_parameter_page(self, page, wait=True):
        """The page of 8 plugin parameters shown (from 0)."""
        return self._send_msg_to_app('/track/setParameterPage', [self.track.uuid, self.uuid, page], wait=wait)

    def set_plugin_program(self, program, wait=True):
        """Load an effect preset (a plugin program or a built-in effect's preset) by its zero-based index."""
        return self._send_msg_to_app('/track/setPluginProgram', [self.track.uuid, self.uuid, program], wait=wait)

    def list_presets(self, timeout=None) -> List[str]:
        """The user presets of the effect (saved in Shepherd's data folder, for every session)."""
        result = self._send_msg_to_app('/track/listPresets', [self.track.uuid, self.uuid], wait=True, timeout=timeout)
        return result.get('presets', []) if result else []

    def save_preset(self, name, wait=True):
        """Saves the effect's settings as a user preset (replacing one of that name)."""
        return self._send_msg_to_app('/track/savePreset', [self.track.uuid, self.uuid] + [name], wait=wait)

    def load_preset(self, name, wait=True):
        """Loads a user preset into the effect."""
        return self._send_msg_to_app('/track/loadPreset', [self.track.uuid, self.uuid] + [name], wait=wait)

    def rename_preset(self, name, new_name, wait=True):
        """Renames a user preset of the effect."""
        return self._send_msg_to_app('/track/renamePreset', [self.track.uuid, self.uuid] + [name, new_name], wait=wait)

    def delete_preset(self, name, wait=True):
        """Deletes a user preset of the effect."""
        return self._send_msg_to_app('/track/deletePreset', [self.track.uuid, self.uuid] + [name], wait=wait)



class HardwareDevice(BaseShepherdClass):

    """A hardware device: a MIDI output (type 1) that tracks send their MIDI to, or a MIDI input (type 0) that plays
    the tracks. Their list is in hardwareDevices.json (see State.set_hardware_devices)."""
    allow_aftertouch_messages: bool
    allow_channel_pressure_messages: bool
    allow_controller_messages: bool
    allow_note_messages: bool
    allow_pitch_bend_messages: bool
    allowed_midi_input_channel: int
    audio_input_channels: str
    control_change_mapping: str
    control_change_messages_are_relative: bool
    midi_cc_parameter_values_list: str
    midi_channel: int
    midi_input_device_name: str
    midi_output_device_name: str
    mpe: bool
    mpe_member_channels: int
    name: str
    notes_mapping: str
    short_name: str
    type: int

    _midi_cc_parameter_values_list_used_for_splitting = None
    _midi_cc_parameter_values_list_splitted = []

    def is_type_output(self):
        """Whether it is an output device."""
        return self.type == 1

    def is_type_input(self):
        """Whether it is an input device."""
        return self.type == 0

    def send_midi(self, msg: 'mido.Message', wait=True):
        """Sends a MIDI message (a mido.Message, or anything with a bytes() method) to the output device now."""
        return self._send_msg_to_app('/device/sendMidi', [self.name] + msg.bytes(), wait=wait)

    def all_notes_off(self, wait=True):
        """Sends all notes off to the output device."""
        return self._send_msg_to_app('/device/sendAllNotesOff', [self.name], wait=wait)

    def load_preset(self, bank, preset, wait=True):
        """Loads a preset of the output device (a bank select and a program change)."""
        return self._send_msg_to_app('/device/loadDevicePreset', [self.name, bank, preset], wait=wait)

    def get_current_midi_cc_parameter_value(self, midi_cc_num) -> int:
        """The last value (0-127) sent to the output device for a control change number."""
        if self.midi_cc_parameter_values_list != self._midi_cc_parameter_values_list_used_for_splitting:
            self._midi_cc_parameter_values_list_used_for_splitting = self.midi_cc_parameter_values_list
            self._midi_cc_parameter_values_list_splitted = self.midi_cc_parameter_values_list.split(',')
        return int(self._midi_cc_parameter_values_list_splitted[midi_cc_num])

    def set_mpe(self, enabled, wait=True):
        """Whether the output device gets MPE (kept in hardwareDevices.json)."""
        return self._send_msg_to_app('/device/setMpe', [self.name, 1 if enabled else 0], wait=wait)

    def set_notes_mapping(self, mapping, wait=True):
        """How the input device's notes are mapped: 128 MIDI notes (the note each one plays)."""
        return self._send_msg_to_app('/device/setNotesMapping', [self.name, ",".join([str(item) for item in mapping])], wait=wait)

    def set_control_change_mapping(self, mapping, wait=True):
        """How the input device's control changes are mapped: 128 control change numbers."""
        return self._send_msg_to_app('/device/setCCMapping', [self.name, ",".join([str(item) for item in mapping])], wait=wait)


class ShepherdBackendInterface(StateSynchronizer):

    """The connection to Shepherd that keeps the State in sync (ShepherdBackendControllerApp.shepherd_interface)."""
    app: Optional[ShepherdBackendControllerApp] = None
    state: Optional[State] = None
    elements_uuids_map = {}
    state_never_synced = True

    def __init__(self, *args, **kwargs):
        self.state = None
        self.elements_uuids_map = {}
        self.full_state_condition = threading.Condition()
        self.app = kwargs.get('app', None)
        if 'app' in kwargs: del kwargs['app']
        debugger_port = kwargs.get('debugger_port', None)
        if 'debugger_port' in kwargs: del kwargs['debugger_port']
        super().__init__(*args, **kwargs)
        if debugger_port is not None:
            from .state_debugger import start_state_debugger  # Needs flask
            start_state_debugger(self, debugger_port)

        global verbose_level
        verbose_level = self.verbose_level

    def _add_element_to_uuid_map(self, element):
        self.elements_uuids_map[element.uuid] = element

    def _remove_element_from_uuid_map(self, uuid):
        del self.elements_uuids_map[uuid]

    def get_element_with_uuid(self, uuid):
        """The object (Track, Clip, SequenceEvent...) with that uuid, or None."""
        return self.elements_uuids_map[uuid]

    def wait_for_session(self, result, timeout=None):
        """After /session/new or /session/load: waits until the full state of the new session arrives (Shepherd sends
        /app_started and pyshepherd asks for it) and returns the new Session. None if result is None (not waited)."""
        if not result or not result.get('session'):
            return None
        session_uuid = result['session']
        deadline = time.time() + (timeout or default_long_timeout)
        with self.full_state_condition:
            while self.state is None or self.state.session is None or self.state.session.uuid != session_uuid:
                remaining = deadline - time.time()
                if remaining <= 0:
                    raise TimeoutError('The state of the new session did not arrive')
                if not self.ws_connection_ok and self.waits_for_results:
                    raise ShepherdConnectionError('The connection to Shepherd was lost')
                self.full_state_condition.wait(min(remaining, 0.5))
            return self.state.session

    def app_has_started(self):
        super().app_has_started()
        if self.app is not None:
            self.app.on_backend_connected()

    def app_connection_lost(self):
        if self.app is not None:
            self.app.on_backend_connection_lost()

    # Node types of the backend's state that pyshepherd represents (updates on other nodes are ignored)
    modelled_node_types = ('STATE', 'SESSION', 'TRACK', 'CLIP', 'SEQUENCE_EVENT', 'STEP_ROW_LENGTH', 'HARDWARE_DEVICES', 'HARDWARE_DEVICE',
                           'TRACK_AUDIO', 'AUDIO_EFFECT') + INFO_NODE_TYPES

    def _get_element_for_update(self, uuid, node_type):
        """The object a state update is about, from the uuid and the type of the node the update names. Nodes without a
        uuid are named by their parent's (see Sequencer::valueTreePropertyChanged in the backend): a track's audio
        settings (TRACK_AUDIO) by the track's, the hardware devices (HARDWARE_DEVICES) by the state's. Raises KeyError
        if there is no such object."""
        if node_type not in self.modelled_node_types:
            raise KeyError(node_type)
        element = self.get_element_with_uuid(uuid)
        if node_type == 'TRACK_AUDIO':
            if not isinstance(element, Track) or element.audio is None:
                raise KeyError(uuid)
            return element.audio
        if node_type in INFO_NODE_TYPES:
            if not isinstance(element, State) or node_type not in element.info_nodes:
                raise KeyError(uuid)
            return element.info_nodes[node_type]
        return element

    def _missing_element(self, update_type, update_data, node_type, error):
        # An update about an object we don't have: our state is out of sync, ask for the full state again (unless it is
        # about a node type pyshepherd doesn't represent). No warning if the full state was already asked for (e.g.
        # after a new session, whose updates can arrive before its full state).
        if node_type in self.modelled_node_types:
            if self.verbose_level >= 1 and not self.should_request_full_state:
                print('WARNING: {} update for an object that does not exist: {} ({})'
                      .format(update_type, update_data[:3], error))
            self.should_request_full_state = True

    def on_state_update(self, update_type, update_data):
        if self.state is None:
            # If we don't have a session built, request new full state and ignore current state update
            self.should_request_full_state = True
            return

        app_notification_data = None
        if update_type == "propertyChanged":
            # update_data: [uuid, node type, property name, new value]
            tree_uuid, node_type, property_name, new_value = update_data[0], update_data[1], update_data[2], \
                ';'.join(update_data[3:])
            try:
                tree_element = self._get_element_for_update(tree_uuid, node_type)
            except KeyError as e:
                self._missing_element(update_type, update_data, node_type, e)
            else:
                python_name = modified_prop_name(property_name)
                old_value = getattr(tree_element, python_name, None)
                tree_element._set_property(property_name, new_value)
                app_notification_data = {
                    'updateType': update_type,
                    'affectedElement': tree_element,
                    'propertyName': python_name,
                    'oldValue': old_value,
                    'newValue': new_value,
                }

        elif update_type == "addedChild":
            # update_data: [parent uuid, parent node type, index in the parent, the child as XML]
            parent_uuid, parent_type = update_data[0], update_data[1]
            try:
                parent_tree_element = self._get_element_for_update(parent_uuid, parent_type)
            except KeyError as e:
                self._missing_element(update_type, update_data, parent_type, e)
            else:
                index = int(update_data[2])
                child = parse_xml(update_data[3])
                added_tree_element = None
                if child.tag == 'TRACK' and isinstance(parent_tree_element, Session):
                    added_tree_element = self._build_track(child, parent_tree_element)
                    parent_tree_element._add_track(added_tree_element, position=index)
                elif child.tag == 'CLIP' and isinstance(parent_tree_element, Track):
                    added_tree_element = self._build_clip(child, parent_tree_element)
                    parent_tree_element._add_clip(added_tree_element, position=index)
                elif child.tag == 'SEQUENCE_EVENT' and isinstance(parent_tree_element, Clip):
                    added_tree_element = self._build_sequence_event(child, parent_tree_element)
                    parent_tree_element._add_sequence_event(added_tree_element, position=index)
                elif child.tag == 'STEP_ROW_LENGTH' and isinstance(parent_tree_element, Clip):
                    added_tree_element = self._register(StepRowLength(child, self, parent=parent_tree_element))
                    parent_tree_element._add_step_row_length(added_tree_element)
                elif child.tag == 'HARDWARE_DEVICE' and isinstance(parent_tree_element, State):
                    added_tree_element = self._build_hardware_device(child, parent_tree_element)
                    parent_tree_element._add_hardware_device(added_tree_element, position=index)
                elif child.tag == 'TRACK_AUDIO' and isinstance(parent_tree_element, Track):
                    added_tree_element = self._build_track_audio(child, parent_tree_element)
                    parent_tree_element.audio = added_tree_element
                elif child.tag in INFO_NODE_TYPES and isinstance(parent_tree_element, State):
                    added_tree_element = InfoNode(child, self, parent=parent_tree_element)
                    parent_tree_element.info_nodes[child.tag] = added_tree_element
                elif child.tag == 'AUDIO_EFFECT' and isinstance(parent_tree_element, TrackAudio):
                    added_tree_element = self._build_audio_effect(child, parent_tree_element)
                    parent_tree_element._add_effect(added_tree_element, position=index)
                elif self.verbose_level >= 2:
                    print('WARNING: added child of a type that is not handled: {}'.format(child.tag))
                app_notification_data = {
                    'updateType': update_type,
                    'parentElement': parent_tree_element,
                    'addedElement': added_tree_element
                }

        elif update_type == "removedChild":
            # update_data: [uuid, node type]
            child_uuid, node_type = update_data[0], update_data[1]
            try:
                tree_element = self._get_element_for_update(child_uuid, node_type)
            except KeyError as e:
                self._missing_element(update_type, update_data, node_type, e)
            else:
                parent_tree_element = tree_element._parent
                removed_element_type = type(tree_element)
                if isinstance(tree_element, Track):
                    tree_element.session._remove_track_with_uuid(child_uuid)
                elif isinstance(tree_element, Clip):
                    tree_element.track._remove_clip_with_uuid(child_uuid)
                elif isinstance(tree_element, SequenceEvent):
                    tree_element.clip._remove_sequence_event_with_uuid(child_uuid)
                elif isinstance(tree_element, StepRowLength):
                    tree_element.clip._remove_step_row_length_with_uuid(child_uuid)
                elif isinstance(tree_element, HardwareDevice):
                    self.state._remove_hardware_device_with_uuid(child_uuid)
                elif isinstance(tree_element, TrackAudio):
                    tree_element.track.audio = None
                elif isinstance(tree_element, AudioEffect):
                    tree_element.track_audio._remove_effect_with_uuid(child_uuid)
                else:
                    removed_element_type = None
                    if self.verbose_level >= 1:
                        print('WARNING: removed element of a type that is not handled: {}'.format(tree_element))
                if removed_element_type is not None:
                    self._remove_from_uuid_map_recursively(tree_element)
                app_notification_data = {
                    'updateType': update_type,
                    'parentElement': parent_tree_element,
                    'removedElementType': removed_element_type,
                    'removedElementUUID': child_uuid,
                }

        elif update_type == "movedChild":
            # update_data: [parent uuid, parent node type, old index, new index]
            parent_uuid, parent_type = update_data[0], update_data[1]
            try:
                parent_tree_element = self._get_element_for_update(parent_uuid, parent_type)
                old_index, new_index = int(update_data[2]), int(update_data[3])
            except (KeyError, ValueError, IndexError) as e:
                self._missing_element(update_type, update_data, parent_type, e)
            else:
                children = self._children_list(parent_tree_element)
                if children is not None and 0 <= old_index < len(children) and 0 <= new_index < len(children):
                    children.insert(new_index, children.pop(old_index))
                    app_notification_data = {
                        'updateType': update_type,
                        'parentElement': parent_tree_element,
                        'movedElement': children[new_index],
                        'oldIndex': old_index,
                        'newIndex': new_index,
                    }
                elif children is not None:
                    self.should_request_full_state = True  # Out of sync

        # Notify app that state was updated
        if self.app is not None and app_notification_data is not None:
            self.app.on_state_update_received(app_notification_data)

    @staticmethod
    def _children_list(element):
        """The list of an object's children that the backend's child order is (tracks, clips, events, effects...)."""
        for attribute in ('tracks', 'clips', 'sequence_events', 'effects', 'hardware_devices'):
            if isinstance(getattr(element, attribute, None), list):
                return getattr(element, attribute)
        return None

    def _remove_from_uuid_map_recursively(self, element):
        for child in getattr(element, 'clips', []) + getattr(element, 'sequence_events', []) \
                + getattr(element, 'step_row_lengths', []) + getattr(element, 'effects', []):
            self._remove_from_uuid_map_recursively(child)
        if getattr(element, 'audio', None) is not None:
            self._remove_from_uuid_map_recursively(element.audio)
        if element.uuid:
            self.elements_uuids_map.pop(element.uuid, None)

    def on_full_state_received(self, full_state):
        old_session_uuid = self.state.session.uuid if self.state is not None and self.state.session is not None \
            else None
        old_elements = list(self.elements_uuids_map.values())
        old_session = self.state.session if self.state is not None else None
        with self.full_state_condition:
            self.build_objects_from_full_state(full_state)
            if old_session is not None and (self.state.session is None or old_session_uuid != self.state.session.uuid):
                # The objects of the old session (and the old state's) can no longer send actions
                for element in old_elements + [old_session]:
                    element._stale = True
                    if getattr(element, 'audio', None) is not None:
                        element.audio._stale = True
            self.full_state_condition.notify_all()

        if self.app is not None:
            # Notify app that new state has been fully loaded
            self.app.on_full_state_received()

            # Notify app that this is the first time state is synced
            if self.state_never_synced:
                self.app.on_state_first_synced()

            # If session uuid has changed, notify that new session has been loaded
            if self.state.session is not None and old_session_uuid != self.state.session.uuid:
                self.app.on_new_session_loaded()
        self.state_never_synced = False

    # Building the objects from the backend's state (ElementTree elements)

    def _register(self, element):
        if getattr(element, 'uuid', None):
            self._add_element_to_uuid_map(element)
        return element

    def _build_sequence_event(self, element, clip):
        return self._register(SequenceEvent(element, self, parent=clip))

    def _build_clip(self, element, track):
        clip = self._register(Clip(element, self, parent=track))
        for sequence_event_element in element.findall('SEQUENCE_EVENT'):
            clip._add_sequence_event(self._build_sequence_event(sequence_event_element, clip))
        for row_element in element.findall('STEP_ROW_LENGTH'):
            clip._add_step_row_length(self._register(StepRowLength(row_element, self, parent=clip)))
        return clip

    def _build_audio_effect(self, element, track_audio):
        return self._register(AudioEffect(element, self, parent=track_audio))

    def _build_track_audio(self, element, track):
        track_audio = TrackAudio(element, self, parent=track)  # No uuid: found by the track's
        for effect_element in element.findall('AUDIO_EFFECT'):
            track_audio._add_effect(self._build_audio_effect(effect_element, track_audio))
        return track_audio

    def _build_track(self, element, session):
        track = self._register(Track(element, self, parent=session))
        for clip_element in element.findall('CLIP'):
            track._add_clip(self._build_clip(clip_element, track))
        track_audio_element = element.find('TRACK_AUDIO')
        if track_audio_element is not None:
            track.audio = self._build_track_audio(track_audio_element, track)
        return track

    def _build_hardware_device(self, element, state):
        return self._register(HardwareDevice(element, self, parent=state))

    def build_objects_from_full_state(self, full_state):
        """Builds the objects from the backend's full state: an ElementTree element (the STATE, or one that contains
        it) or the XML string."""
        if isinstance(full_state, (str, bytes)):
            full_state = parse_xml(full_state if isinstance(full_state, str) else full_state.decode('utf-8'))
        root_element = full_state if full_state.tag == 'STATE' else full_state.find('.//STATE')
        if root_element is None:
            raise ValueError('The full state has no STATE element')

        self.elements_uuids_map = {}
        state = self._register(State(root_element, self))  # Add properties from state root object

        # Add hardware devices
        hardware_devices_element = root_element.find('HARDWARE_DEVICES')
        if hardware_devices_element is not None:
            for hardware_device_element in hardware_devices_element.findall('HARDWARE_DEVICE'):
                state._add_hardware_device(self._build_hardware_device(hardware_device_element, state))

        # The read-only nodes (audio device, MIDI ports, device definitions, plugins)
        for node_type in INFO_NODE_TYPES:
            node_element = root_element.find(node_type)
            if node_element is not None:
                state.info_nodes[node_type] = InfoNode(node_element, self, parent=state)

        # Add session and all related objects
        session_element = root_element.find('SESSION')
        if session_element is not None:
            session = self._register(Session(session_element, self, parent=state))
            for track_element in session_element.findall('TRACK'):
                session._add_track(self._build_track(track_element, session))
            state.session = session
        self.state = state

        self.state.send_controller_ready_message_to_backend()


class ShepherdBackendControllerApp(object):

    """An app that controls Shepherd: subclass it, write what it does in main() and call run(). Its state and
    session are kept in sync with Shepherd; the on_... methods are called as things happen (in the connection's
    thread: actions called there don't wait for their results)."""
    shepherd_interface: ShepherdBackendInterface

    def __init__(self, ws_port=8126, verbose_level=1, debugger_port=None, connect=True, ws_host='localhost'):
        """ws_port, ws_host: where Shepherd is (the address in its About panel: ws://<host>:<port>/shepherd_coms/).
        connect: whether to connect to the backend (False to feed it messages, e.g. in tests)."""
        self.shepherd_interface = ShepherdBackendInterface(app=self,
                                                           ws_host=ws_host,
                                                           ws_port=ws_port,
                                                           verbose_level=verbose_level,
                                                           debugger_port=debugger_port,
                                                           connect=connect)

    @property
    def state(self) -> Optional[State]:
        """The State, kept in sync with Shepherd (None until it is first received)."""
        try:
            return self.shepherd_interface.state
        except AttributeError as e:
            pass
        return None

    @property
    def session(self) -> Optional[Session]:
        """The loaded Session (None until the state is first received)."""
        try:
            return self.shepherd_interface.state.session
        except AttributeError as e:
            pass
        return None

    def disconnect(self):
        """Closes the connection to Shepherd (the app stops trying to reconnect)."""
        self.shepherd_interface.disconnect()

    def wait_for_state(self, timeout=10):
        """Waits until the state has been synced with Shepherd (raises TimeoutError if it isn't within timeout)."""
        interface = self.shepherd_interface
        deadline = time.time() + timeout
        with interface.full_state_condition:
            while interface.state is None or interface.state.session is None:
                remaining = deadline - time.time()
                if remaining <= 0:
                    raise TimeoutError('Could not get the state from Shepherd (is it running?)')
                interface.full_state_condition.wait(min(remaining, 0.5))

    def main(self):
        """What the app does once the state is synced (see run). Its actions wait for their results."""
        pass

    def run(self, timeout=10, disconnect=True):
        """Waits for the state (TimeoutError if Shepherd doesn't answer within timeout), calls main() in this thread,
        and then disconnects (unless disconnect is False). The usual way to write a script:

            class App(ShepherdBackendControllerApp):
                def main(self):
                    self.session.tracks[0].clips[0].play()

            App().run()
        """
        try:
            self.wait_for_state(timeout=timeout)
            return self.main()
        finally:
            if disconnect:
                self.disconnect()

    def on_backend_connected(self):
        """Called when the connection to Shepherd opens (again, after it was lost)."""
        pass

    def on_backend_connection_lost(self):
        """Called when the connection to Shepherd is lost (it tries to connect again)."""
        pass

    def on_full_state_received(self):
        """Called when the full state has been received (the objects were built again)."""
        pass

    def on_state_update_received(self, update_data):
        """Called after each change of the state, with a dict: updateType ('propertyChanged', 'addedChild',
        'removedChild' or 'movedChild') and, by type, affectedElement, propertyName, oldValue and newValue;
        parentElement and addedElement; parentElement, removedElementType and removedElementUUID; or parentElement,
        movedElement, oldIndex and newIndex."""
        pass

    def on_state_first_synced(self):
        """Called once, the first time the state has been received."""
        pass

    def on_new_session_loaded(self):
        """Called when another session is loaded (or a new one started): the objects of the previous one are stale."""
        pass
