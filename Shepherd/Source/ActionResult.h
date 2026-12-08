/*
  ==============================================================================

    ActionResult.h

    What an action returns (Sequencer::performAction): ok (with a result, e.g.
    the uuid of what it made), an error (with its text), or started (long
    actions: freezing, loading a plugin or an audio file, changing the audio
    device). A started action calls its completion when it finishes, with ok
    or an error. API clients get the result as /actionResult (see
    Sequencer::wsMessageReceived).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

struct ActionResult
{
    enum class Status { ok, error, started };

    Status status = Status::ok;
    juce::String error;  // The error's text
    juce::var result;    // An object (e.g. {"effect": "<uuid>"}), or void

    static ActionResult ok (juce::var resultToUse = {}) { ActionResult r; r.result = std::move (resultToUse); return r; }
    static ActionResult fail (const juce::String& text) { ActionResult r; r.status = Status::error; r.error = text; return r; }
    static ActionResult started() { ActionResult r; r.status = Status::started; return r; }

    /** An object with one property, as results are (e.g. with ("effect", uuid)). */
    static juce::var object (const juce::String& name, const juce::var& value)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty (name, value);
        return juce::var (object);
    }

    bool isOk() const { return status == Status::ok; }
    bool isError() const { return status == Status::error; }
    bool isStarted() const { return status == Status::started; }

    juce::String statusText() const { return status == Status::ok ? "ok" : status == Status::error ? "error" : "started"; }
};

/** Called when a started action finishes (message thread), with ok or an error. */
using ActionCompletion = std::function<void (const ActionResult&)>;
