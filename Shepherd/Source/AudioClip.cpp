/*
  ==============================================================================

    AudioClip.cpp

  ==============================================================================
*/

#include "AudioClip.h"
#include "signalsmith-stretch.h"

juce::String AudioClipSource::keyFor (const juce::String& file, float stretch, float pitch)
{
    return file + "|" + juce::String (stretch, 4) + "|" + juce::String (pitch, 3);
}

std::shared_ptr<const juce::AudioBuffer<float>> stretchAudio (const juce::AudioBuffer<float>& original, double sampleRate, double stretch, float pitch)
{
    // Signalsmith Stretch (as SOURCE): the output starts after the stretcher's latency, which is dropped
    const int length = original.getNumSamples();
    signalsmith::stretch::SignalsmithStretch<float> stretcher;
    stretcher.presetDefault (2, (float) sampleRate);
    stretcher.setTransposeSemitones (pitch);
    const double ratio = juce::jlimit (0.25, 4.0, stretch);
    const int wanted = juce::jmax (1, (int) std::round (length * ratio));
    const int latency = (int) std::round (stretcher.inputLatency() * ratio) + stretcher.outputLatency();
    const int outputLength = wanted + latency;
    const int inputLength = juce::jmax (length, (int) std::round (outputLength / ratio));
    juce::AudioBuffer<float> input (2, inputLength);
    input.clear();
    for (int c = 0; c < 2; ++c)
        input.copyFrom (c, 0, original, juce::jmin (c, original.getNumChannels() - 1), 0, length);
    juce::AudioBuffer<float> output (2, outputLength);
    output.clear();
    stretcher.process (input.getArrayOfReadPointers(), inputLength, output.getArrayOfWritePointers(), outputLength);
    auto stretched = std::make_shared<juce::AudioBuffer<float>> (2, wanted);
    for (int c = 0; c < 2; ++c)
        stretched->copyFrom (c, 0, output, c, juce::jmin (latency, outputLength - wanted), wanted);
    return stretched;
}

std::shared_ptr<const AudioClipSource> AudioClipSource::make (const juce::File& file, float stretch, float pitch)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 1 || reader->sampleRate <= 0.0)
        return nullptr;
    const int length = (int) std::min<juce::int64> (reader->lengthInSamples, std::numeric_limits<int>::max() / 4);
    juce::AudioBuffer<float> original (2, length);
    reader->read (&original, 0, length, 0, true, true);  // Mono: in both channels

    auto source = std::make_shared<AudioClipSource>();
    source->file = file.getFileName();
    source->sampleRate = reader->sampleRate;
    source->originalSeconds = length / reader->sampleRate;
    source->stretch = juce::jlimit (0.25f, 4.0f, stretch);
    source->pitch = juce::jlimit (-24.0f, 24.0f, pitch);

    if (std::abs (source->stretch - 1.0f) < 0.0001f && std::abs (source->pitch) < 0.001f)
        source->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (original));
    else
        source->audio = stretchAudio (original, reader->sampleRate, source->stretch, source->pitch);

    // Peaks, for drawing
    const auto& audio = *source->audio;
    const int blocks = (audio.getNumSamples() + peakBlock - 1) / peakBlock;
    source->peaks.resize ((size_t) blocks);
    for (int b = 0; b < blocks; ++b)
    {
        const int from = b * peakBlock, count = juce::jmin (peakBlock, audio.getNumSamples() - from);
        source->peaks[(size_t) b] = juce::jmax (audio.getMagnitude (0, from, count), audio.getMagnitude (1, from, count));
    }
    return source;
}

void AudioClipPlayback::render (juce::AudioBuffer<float>& destination, juce::Range<double> slice, double clipLength, int numSamples, double hostSampleRate, bool applyGain) const
{
    if (source == nullptr || source->audio == nullptr || numSamples <= 0 || slice.getLength() <= 0.0 || clipLength <= 0.0)
        return;
    const auto& audio = *source->audio;
    const int length = audio.getNumSamples();
    if (length < 2)
        return;
    // The slice's beats as seconds of the clip (at the tempo of the slice), then the source's samples (interpolated)
    const double secondsPerBeat = numSamples / hostSampleRate / slice.getLength();
    const double beatsPerSample = slice.getLength() / numSamples;
    const float g = applyGain ? gain : 1.0f;
    const auto* inLeft = audio.getReadPointer (0);
    const auto* inRight = audio.getReadPointer (1);
    auto* outLeft = destination.getWritePointer (0);
    auto* outRight = destination.getWritePointer (juce::jmin (1, destination.getNumChannels() - 1));
    for (int i = 0; i < numSamples; ++i)
    {
        double beat = std::fmod (slice.getStart() + i * beatsPerSample, clipLength);
        if (beat < 0.0)
            beat += clipLength;
        const double position = sampleAt (beat * secondsPerBeat);
        if (position < 0.0 || position >= length - 1)
            continue;
        const int index = (int) position;
        const float fraction = (float) (position - index);
        outLeft[i] += g * (inLeft[index] + fraction * (inLeft[index + 1] - inLeft[index]));
        outRight[i] += g * (inRight[index] + fraction * (inRight[index + 1] - inRight[index]));
    }
}

float AudioClipPlayback::peakBetween (double fromSeconds, double toSeconds) const
{
    if (source == nullptr || source->peaks.empty())
        return 0.0f;
    const double a = sampleAt (fromSeconds) / AudioClipSource::peakBlock, b = sampleAt (toSeconds) / AudioClipSource::peakBlock;
    const int first = (int) std::floor (juce::jmin (a, b)), last = (int) std::ceil (juce::jmax (a, b));
    float peak = 0.0f;
    for (int i = juce::jmax (0, first); i <= last && i < (int) source->peaks.size(); ++i)
        peak = juce::jmax (peak, source->peaks[(size_t) i]);
    return juce::jmin (1.0f, peak * gain);
}
