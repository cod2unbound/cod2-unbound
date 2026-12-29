#include "live.h"

int main(int argc, char **argv)
{
    return argc == 2 ? SpMissionSweep(argv[1]) : 2;
}
