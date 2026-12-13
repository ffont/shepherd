// Offline PaulStretch-style phase randomization with overlap-add synthesis.

#include "SpectralStretch.h"
#include "AudioClip.h"
#include "../3rdParty/pstretch/fft.h"

bool SpectralStretch::render (const AudioClipPlayback& playback, double beats, double bpm, double factor,
                              double windowSeconds, const juce::File& destination, const juce::ThreadPoolJob& job)
{
    constexpr double rate = 48000.0;
    const auto sourceSamples = juce::roundToInt (beats * 60.0 * rate / bpm);
    const auto outputSamples = juce::roundToInt ((double) sourceSamples * factor);
    if (sourceSamples < 2 || outputSamples < 2 || outputSamples > 30 * 60 * (int) rate)
        return false;

    const int size = juce::jlimit (512, 65536, juce::nextPowerOfTwo (juce::roundToInt (windowSeconds * rate)));
    const int hop = size / 2;
    std::vector<uint16_t> bitReverse ((size_t) size);
    std::vector<float> cosines ((size_t) hop), sines ((size_t) hop), window ((size_t) size);
    std::vector<float> phaseCos ((size_t) hop), phaseSin ((size_t) hop);
    std::vector<float> real ((size_t) size), imag ((size_t) size);
    spotykach::pstretch::FFT fft;
    if (! fft.init (size, cosines.data(), sines.data(), bitReverse.data()))
        return false;
    for (int i = 0; i < size; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);

    juce::AudioBuffer<float> original (2, sourceSamples), overlap (2, hop), block (2, hop);
    original.clear();
    overlap.clear();
    playback.render (original, { 0.0, beats }, beats, sourceSamples, rate);

    auto output = destination.createOutputStream();
    if (output == nullptr)
        return false;
    juce::WavAudioFormat format;
    auto stream = std::unique_ptr<juce::OutputStream> (output.release());
    auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));
    if (writer == nullptr)
        return false;

    juce::Random random (0x50737472);
    for (int frame = -hop; frame < outputSamples; frame += hop)
    {
        if (job.shouldExit())
            return false;
        const int from = juce::roundToInt ((double) (frame + hop) / factor) - hop;
        // Apply the same phase rotation to both channels to retain their relative phase.
        for (int bin = 1; bin < hop; ++bin)
        {
            const float phase = random.nextFloat() * juce::MathConstants<float>::twoPi;
            phaseCos[(size_t) bin] = std::cos (phase);
            phaseSin[(size_t) bin] = std::sin (phase);
        }
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto* source = original.getReadPointer (channel);
            const auto first = juce::jmax (0, -from), last = juce::jmin (size, sourceSamples - from);
            std::fill (real.begin(), real.end(), 0.0f);
            std::fill (imag.begin(), imag.end(), 0.0f);
            for (int i = first; i < last; ++i)
                real[(size_t) i] = source[from + i] * window[(size_t) i];
            fft.transform (real.data(), imag.data(), false);

            for (int bin = 1; bin < hop; ++bin)
            {
                const auto k = (size_t) bin, mirror = (size_t) (size - bin);
                const auto re = real[k] * phaseCos[k] - imag[k] * phaseSin[k];
                const auto im = imag[k] * phaseCos[k] + real[k] * phaseSin[k];
                real[k] = real[mirror] = re;
                imag[k] = im;
                imag[mirror] = -im;
            }
            fft.transform (real.data(), imag.data(), true);

            auto* previous = overlap.getWritePointer (channel);
            auto* samples = block.getWritePointer (channel);
            for (int i = 0; i < hop; ++i)
            {
                const auto a = window[(size_t) i], b = window[(size_t) (i + hop)];
                samples[i] = (previous[i] + real[(size_t) i] * a) / (a * a + b * b);
                previous[i] = real[(size_t) (i + hop)] * b;
            }
        }
        if (frame >= 0 && ! writer->writeFromAudioSampleBuffer (block, 0, juce::jmin (hop, outputSamples - frame)))
            return false;
    }
    return writer->flush();
}
