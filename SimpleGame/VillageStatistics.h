#pragma once

// Mutually exclusive resident activity counts; dead is excluded from the living total.
struct VillageMoodStatistics
{
    int calm = 0;
    int working = 0;
    int socializing = 0;
    int traveling = 0;
    int fearful = 0;
    int unobserved = 0;
    int dead = 0;
    int security = 100;
    int prosperity = 0;
};
