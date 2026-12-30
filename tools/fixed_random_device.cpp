// Takes the chance out of std::random_device, from which every mission draws its seed: put before a
// program with LD_PRELOAD, two runs of the same input are the same picture for picture. For
// tools/compare_builds.py, which compiles it:
//
//     c++ -shared -fPIC -o fixed_random_device.so tools/fixed_random_device.cpp
//
// Only for GCC's libstdc++ linked as a shared library, as on Linux.

#include <random>

std::random_device::result_type std::random_device::_M_getval()
{
    return 20261230u;
}
