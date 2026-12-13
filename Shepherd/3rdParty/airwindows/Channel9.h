// Adapted from Airwindows Channel9. Copyright (c) 2016 airwindows, Airwindows uses the MIT license
// See AirwindowsLicense.txt.
// https://github.com/airwindows/airwindows/tree/b2b3533beb4fe1940dee3f0c13e4ccf2e775c137/plugins/LinuxVST/src/Channel9
// The float DSP is retained with a portable, in-place stereo buffer interface.

#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace airwindows
{
class Channel9
{
public:
    using Parameters = std::array<float, 3>;

    Channel9()
    {
        fpdL = 0x2545f491u;

        fpdR = 0x85ebca6bu;
        iirSampleLA = 0.0;
        iirSampleRA = 0.0;
        iirSampleLB = 0.0;
        iirSampleRB = 0.0;
        lastSampleAL = lastSampleBL = lastSampleCL = 0.0;
        lastSampleAR = lastSampleBR = lastSampleCR = 0.0;
        flip = false;
        iirAmount = 0.005832;
        threshold = 0.33362176; //instantiating with Neve values
        cutoff = 28811.0;
    }

    void process (float* left, float* right, int sampleFrames, double sampleRate, const Parameters& parameters)
    {
        const auto [A, B, C] = parameters;
        switch((int)( A * 4.999 ))
        {
            case 0: iirAmount = 0.005832; threshold = 0.33362176; cutoff = 28811.0; break; //Neve
            case 1: iirAmount = 0.004096; threshold = 0.59969536; cutoff = 27216.0; break; //API
            case 2: iirAmount = 0.004913; threshold = 0.84934656; cutoff = 23011.0; break; //SSL
            case 3: iirAmount = 0.009216; threshold = 0.149; cutoff = 18544.0; break; //Teac
            case 4: iirAmount = 0.011449; threshold = 0.092; cutoff = 19748.0; break; //Mackie
            default: break; //should not happen
        }


        double overallscale = 1.0;
        overallscale /= 44100.0;
        overallscale *= sampleRate;
        double localiirAmount = iirAmount / overallscale;
        double localthreshold = threshold; //we've learned not to try and adjust threshold for sample rate
        double density = B*2.0; //0-2
        double phattity = density - 1.0;
        if (density > 1.0) density = 1.0; //max out at full wet for Spiral aspect
        if (phattity < 0.0) phattity = 0.0; //
        double nonLin = 5.0-density; //number is smaller for more intense, larger for more subtle
        biquadB[0] = biquadA[0] = cutoff / sampleRate;
        biquadA[1] = 1.618033988749894848204586;
        biquadB[1] = 0.618033988749894848204586;

        double K = std::tan(3.14159265358979323846 * biquadA[0]); //lowpass
        double norm = 1.0 / (1.0 + K / biquadA[1] + K * K);
        biquadA[2] = K * K * norm;
        biquadA[3] = 2.0 * biquadA[2];
        biquadA[4] = biquadA[2];
        biquadA[5] = 2.0 * (K * K - 1.0) * norm;
        biquadA[6] = (1.0 - K / biquadA[1] + K * K) * norm;

        K = std::tan(3.14159265358979323846 * biquadA[0]);
        norm = 1.0 / (1.0 + K / biquadB[1] + K * K);
        biquadB[2] = K * K * norm;
        biquadB[3] = 2.0 * biquadB[2];
        biquadB[4] = biquadB[2];
        biquadB[5] = 2.0 * (K * K - 1.0) * norm;
        biquadB[6] = (1.0 - K / biquadB[1] + K * K) * norm;

        while (--sampleFrames >= 0)
        {
            double inputSampleL = *left;
            double inputSampleR = *right;
            if (std::fabs(inputSampleL)<1.18e-23) inputSampleL = fpdL * 1.18e-17;
            if (std::fabs(inputSampleR)<1.18e-23) inputSampleR = fpdR * 1.18e-17;
            double tempSample;

            if (biquadA[0] < 0.49999) {
                tempSample = biquadA[2]*inputSampleL+biquadA[3]*biquadA[7]+biquadA[4]*biquadA[8]-biquadA[5]*biquadA[9]-biquadA[6]*biquadA[10];
                biquadA[8] = biquadA[7]; biquadA[7] = inputSampleL; if (std::fabs(tempSample)<1.18e-37) tempSample = 0.0; inputSampleL = tempSample;
                biquadA[10] = biquadA[9]; biquadA[9] = inputSampleL; //DF1 left
                tempSample = biquadA[2]*inputSampleR+biquadA[3]*biquadA[11]+biquadA[4]*biquadA[12]-biquadA[5]*biquadA[13]-biquadA[6]*biquadA[14];
                biquadA[12] = biquadA[11]; biquadA[11] = inputSampleR; if (std::fabs(tempSample)<1.18e-37) tempSample = 0.0; inputSampleR = tempSample;
                biquadA[14] = biquadA[13]; biquadA[13] = inputSampleR; //DF1 right
            }

            double dielectricScaleL = std::fabs(2.0-((inputSampleL+nonLin)/nonLin));
            double dielectricScaleR = std::fabs(2.0-((inputSampleR+nonLin)/nonLin));

            if (flip)
            {
                if (std::fabs(iirSampleLA)<1.18e-37) iirSampleLA = 0.0;
                iirSampleLA = (iirSampleLA * (1.0 - (localiirAmount * dielectricScaleL))) + (inputSampleL * localiirAmount * dielectricScaleL);
                inputSampleL = inputSampleL - iirSampleLA;
                if (std::fabs(iirSampleRA)<1.18e-37) iirSampleRA = 0.0;
                iirSampleRA = (iirSampleRA * (1.0 - (localiirAmount * dielectricScaleR))) + (inputSampleR * localiirAmount * dielectricScaleR);
                inputSampleR = inputSampleR - iirSampleRA;
            }
            else
            {
                if (std::fabs(iirSampleLB)<1.18e-37) iirSampleLB = 0.0;
                iirSampleLB = (iirSampleLB * (1.0 - (localiirAmount * dielectricScaleL))) + (inputSampleL * localiirAmount * dielectricScaleL);
                inputSampleL = inputSampleL - iirSampleLB;
                if (std::fabs(iirSampleRB)<1.18e-37) iirSampleRB = 0.0;
                iirSampleRB = (iirSampleRB * (1.0 - (localiirAmount * dielectricScaleR))) + (inputSampleR * localiirAmount * dielectricScaleR);
                inputSampleR = inputSampleR - iirSampleRB;
            }
            //highpass section
            double drySampleL = inputSampleL;
            double drySampleR = inputSampleR;

            if (inputSampleL > 1.0) inputSampleL = 1.0;
            if (inputSampleL < -1.0) inputSampleL = -1.0;
            double phatSampleL = std::sin(inputSampleL * 1.57079633);
            inputSampleL *= 1.2533141373155;
            //clip to 1.2533141373155 to reach maximum output, or 1.57079633 for pure sine 'phat' version

            double distSampleL = std::sin(inputSampleL * std::fabs(inputSampleL)) / ((std::fabs(inputSampleL) == 0.0) ?1:std::fabs(inputSampleL));

            inputSampleL = distSampleL; //purest form is full Spiral
            if (density < 1.0) inputSampleL = (drySampleL*(1-density))+(distSampleL*density); //fade Spiral aspect
            if (phattity > 0.0) inputSampleL = (inputSampleL*(1-phattity))+(phatSampleL*phattity); //apply original Density on top

            if (inputSampleR > 1.0) inputSampleR = 1.0;
            if (inputSampleR < -1.0) inputSampleR = -1.0;
            double phatSampleR = std::sin(inputSampleR * 1.57079633);
            inputSampleR *= 1.2533141373155;
            //clip to 1.2533141373155 to reach maximum output, or 1.57079633 for pure sine 'phat' version

            double distSampleR = std::sin(inputSampleR * std::fabs(inputSampleR)) / ((std::fabs(inputSampleR) == 0.0) ?1:std::fabs(inputSampleR));

            inputSampleR = distSampleR; //purest form is full Spiral
            if (density < 1.0) inputSampleR = (drySampleR*(1-density))+(distSampleR*density); //fade Spiral aspect
            if (phattity > 0.0) inputSampleR = (inputSampleR*(1-phattity))+(phatSampleR*phattity); //apply original Density on top

            //begin L
            double clamp = (lastSampleBL - lastSampleCL) * 0.381966011250105;
            clamp -= (lastSampleAL - lastSampleBL) * 0.6180339887498948482045;
            clamp += inputSampleL - lastSampleAL; //regular slew clamping added

            lastSampleCL = lastSampleBL;
            lastSampleBL = lastSampleAL;
            lastSampleAL = inputSampleL; //now our output relates off lastSampleB

            if (clamp > localthreshold)
                inputSampleL = lastSampleBL + localthreshold;
            if (-clamp > localthreshold)
                inputSampleL = lastSampleBL - localthreshold;

            lastSampleAL = (lastSampleAL*0.381966011250105)+(inputSampleL*0.6180339887498948482045); //split the difference between raw and smoothed for buffer
            //end L

            //begin R
            clamp = (lastSampleBR - lastSampleCR) * 0.381966011250105;
            clamp -= (lastSampleAR - lastSampleBR) * 0.6180339887498948482045;
            clamp += inputSampleR - lastSampleAR; //regular slew clamping added

            lastSampleCR = lastSampleBR;
            lastSampleBR = lastSampleAR;
            lastSampleAR = inputSampleR; //now our output relates off lastSampleB

            if (clamp > localthreshold)
                inputSampleR = lastSampleBR + localthreshold;
            if (-clamp > localthreshold)
                inputSampleR = lastSampleBR - localthreshold;

            lastSampleAR = (lastSampleAR*0.381966011250105)+(inputSampleR*0.6180339887498948482045); //split the difference between raw and smoothed for buffer
            //end R

            flip = !flip;

            if (C < 1.0) {
                inputSampleL *= C;
                inputSampleR *= C;
            }

            if (biquadB[0] < 0.49999) {
                tempSample = biquadB[2]*inputSampleL+biquadB[3]*biquadB[7]+biquadB[4]*biquadB[8]-biquadB[5]*biquadB[9]-biquadB[6]*biquadB[10];
                biquadB[8] = biquadB[7]; biquadB[7] = inputSampleL; if (std::fabs(tempSample)<1.18e-37) tempSample = 0.0; inputSampleL = tempSample;
                biquadB[10] = biquadB[9]; biquadB[9] = inputSampleL; //DF1 left
                tempSample = biquadB[2]*inputSampleR+biquadB[3]*biquadB[11]+biquadB[4]*biquadB[12]-biquadB[5]*biquadB[13]-biquadB[6]*biquadB[14];
                biquadB[12] = biquadB[11]; biquadB[11] = inputSampleR; if (std::fabs(tempSample)<1.18e-37) tempSample = 0.0; inputSampleR = tempSample;
                biquadB[14] = biquadB[13]; biquadB[13] = inputSampleR; //DF1 right
            }

            //begin 32 bit stereo floating point dither
            int expon; std::frexp((float)inputSampleL, &expon);
            fpdL ^= fpdL << 13; fpdL ^= fpdL >> 17; fpdL ^= fpdL << 5;
            inputSampleL += ((double(fpdL)-std::uint32_t(0x7fffffff)) * 5.5e-36l * std::pow(2,expon+62));
            std::frexp((float)inputSampleR, &expon);
            fpdR ^= fpdR << 13; fpdR ^= fpdR >> 17; fpdR ^= fpdR << 5;
            inputSampleR += ((double(fpdR)-std::uint32_t(0x7fffffff)) * 5.5e-36l * std::pow(2,expon+62));
            //end 32 bit stereo floating point dither

            *left = inputSampleL;
            *right = inputSampleR;


            ++left;
            ++right;
        }
    }

private:

    std::uint32_t fpdL {};
    std::uint32_t fpdR {};

    double iirSampleLA {};
    double iirSampleRA {};
    double iirSampleLB {};
    double iirSampleRB {};
    double lastSampleAL {};
    double lastSampleBL {};
    double lastSampleCL {};
    double lastSampleAR {};
    double lastSampleBR {};
    double lastSampleCR {};
    double biquadA[15] {};
    double biquadB[15] {};
    double iirAmount {};
    double threshold {};
    double cutoff {};
    bool flip {};
};
}
