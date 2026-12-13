// Adapted from Airwindows DeBess. Copyright (c) 2016 airwindows, Airwindows uses the MIT license
// See AirwindowsLicense.txt.
// https://github.com/airwindows/airwindows/tree/b2b3533beb4fe1940dee3f0c13e4ccf2e775c137/plugins/LinuxVST/src/DeBess
// The float DSP is retained with a portable, in-place stereo buffer interface.

#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace airwindows
{
class DeBess
{
public:
    using Parameters = std::array<float, 5>;

    DeBess()
    {
        for (int x = 0; x < 41; x++) {
            sL[x] = 0.0; mL[x] = 0.0; cL[x] = 0.0;
            sR[x] = 0.0; mR[x] = 0.0; cR[x] = 0.0;
        }
        ratioAL = ratioBL = 1.0;
        iirSampleAL = 0.0;
        iirSampleBL = 0.0;
        ratioAR = ratioBR = 1.0;
        iirSampleAR = 0.0;
        iirSampleBR = 0.0;

        flip = false;

        fpdL = 0x2545f491u;

        fpdR = 0x85ebca6bu;
    }

    void process (float* left, float* right, int sampleFrames, double sampleRate, const Parameters& parameters)
    {
        const auto [A, B, C, D, E] = parameters;
        double overallscale = 1.0;
        overallscale /= 44100.0;
        overallscale *= sampleRate;

        double intensity = std::pow(A,5)*(8192/overallscale);
        double sharpness = B*40.0;
        if (sharpness < 2) sharpness = 2;
        double speed = 0.1 / sharpness;
        double depth = 1.0 / (C+0.0001);
        double iirAmount = D;
        float monitoring = E;

        while (--sampleFrames >= 0)
        {
            double inputSampleL = *left;
            double inputSampleR = *right;
            if (std::fabs(inputSampleL)<1.18e-23) inputSampleL = fpdL * 1.18e-17;
            if (std::fabs(inputSampleR)<1.18e-23) inputSampleR = fpdR * 1.18e-17;

            sL[0] = inputSampleL; //set up so both [0] and [1] will be input sample
            sR[0] = inputSampleR; //set up so both [0] and [1] will be input sample
            //we only use the [1] so this is just where samples come in
            for (int x = sharpness; x > 0; x--) {
                sL[x] = sL[x-1];
                sR[x] = sR[x-1];
            } //building up a set of slews

            mL[1] = (sL[1]-sL[2])*((sL[1]-sL[2])/1.3);
            mR[1] = (sR[1]-sR[2])*((sR[1]-sR[2])/1.3);
            for (int x = sharpness-1; x > 1; x--) {
                mL[x] = (sL[x]-sL[x+1])*((sL[x-1]-sL[x])/1.3);
                mR[x] = (sR[x]-sR[x+1])*((sR[x-1]-sR[x])/1.3);
            } //building up a set of slews of slews

            double senseL = std::fabs(mL[1] - mL[2]) * sharpness * sharpness;
            double senseR = std::fabs(mR[1] - mR[2]) * sharpness * sharpness;
            for (int x = sharpness-1; x > 0; x--) {
                double multL = std::fabs(mL[x] - mL[x+1]) * sharpness * sharpness;
                if (multL < 1.0) senseL *= multL;
                double multR = std::fabs(mR[x] - mR[x+1]) * sharpness * sharpness;
                if (multR < 1.0) senseR *= multR;
            } //sense is slews of slews times each other

            senseL = 1.0+(intensity*intensity*senseL);
            if (senseL > intensity) {senseL = intensity;}
            senseR= 1.0+(intensity*intensity*senseR);
            if (senseR > intensity) {senseR = intensity;}

            if (flip) {
                iirSampleAL = (iirSampleAL * (1 - iirAmount)) + (inputSampleL * iirAmount);
                iirSampleAR = (iirSampleAR * (1 - iirAmount)) + (inputSampleR * iirAmount);
                ratioAL = (ratioAL * (1.0-speed))+(senseL * speed);
                ratioAR = (ratioAR * (1.0-speed))+(senseR * speed);
                if (ratioAL > depth) ratioAL = depth;
                if (ratioAR > depth) ratioAR = depth;
                if (ratioAL > 1.0) inputSampleL = iirSampleAL+((inputSampleL-iirSampleAL)/ratioAL);
                if (ratioAR > 1.0) inputSampleR = iirSampleAR+((inputSampleR-iirSampleAR)/ratioAR);
            }
            else {
                iirSampleBL = (iirSampleBL * (1 - iirAmount)) + (inputSampleL * iirAmount);
                iirSampleBR = (iirSampleBR * (1 - iirAmount)) + (inputSampleR * iirAmount);
                ratioBL = (ratioBL * (1.0-speed))+(senseL * speed);
                ratioBR = (ratioBR * (1.0-speed))+(senseR * speed);
                if (ratioBL > depth) ratioBL = depth;
                if (ratioBR > depth) ratioBR = depth;
                if (ratioAL > 1.0) inputSampleL = iirSampleBL+((inputSampleL-iirSampleBL)/ratioBL);
                if (ratioAR > 1.0) inputSampleR = iirSampleBR+((inputSampleR-iirSampleBR)/ratioBR);
            }
            flip = !flip;

            if (monitoring > 0.49999) {
                inputSampleL = *left - inputSampleL;
                inputSampleR = *right - inputSampleR;
            }
            //sense monitoring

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

    double sL[41] {}, mL[41] {}, cL[41] {};
    double ratioAL {};
    double ratioBL {};
    double iirSampleAL {};
    double iirSampleBL {};

    double sR[41] {}, mR[41] {}, cR[41] {};
    double ratioAR {};
    double ratioBR {};
    double iirSampleAR {};
    double iirSampleBR {};


    bool flip {};
    std::uint32_t fpdL {};
    std::uint32_t fpdR {};
};
}
