# Python API

The classes of `pyshepherd.pyshepherd`, from their docstrings. Methods that send an action take `wait` (default
`True`): they wait for Shepherd's reply, return its result (or the object it created) and raise
`ShepherdActionError` if it failed. With `wait=False` they return `None` right away. See
[how a script runs](../getting-started.md#how-a-script-runs).

The objects' attributes are the properties of their nodes, kept in sync with Shepherd, with Python names
(`clipLengthInBeats` is `clip.clip_length_in_beats`): the [state tree](state.md) lists them.

## The app

::: pyshepherd.pyshepherd.ShepherdBackendControllerApp

::: pyshepherd.state_synchronizer.ShepherdActionError

::: pyshepherd.state_synchronizer.ShepherdConnectionError

::: pyshepherd.pyshepherd.StaleObjectError

## The state

::: pyshepherd.pyshepherd.State

::: pyshepherd.pyshepherd.Session

::: pyshepherd.pyshepherd.Track

::: pyshepherd.pyshepherd.TrackAudio

::: pyshepherd.pyshepherd.AudioEffect

::: pyshepherd.pyshepherd.Clip

::: pyshepherd.pyshepherd.SequenceEvent

::: pyshepherd.pyshepherd.StepRowLength

::: pyshepherd.pyshepherd.HardwareDevice

## Base classes

::: pyshepherd.pyshepherd.BaseShepherdClass
    options:
      members: false

::: pyshepherd.pyshepherd.ShepherdBackendInterface
    options:
      members:
        - get_element_with_uuid
