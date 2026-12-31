// Fuzzy VJing Player — V4L2 : les appels au systeme, remplaces dans les tests (il n'y a pas de webcam la ou ils tournent). Licence : GPLv3.
#pragma once
#include "camera.h"

namespace camera::v4l
{
struct Calls
{
    std::function<int (const char*)> open;
    std::function<void (int)> close;
    std::function<int (int, unsigned long, void*)> ioctl;
    std::function<void* (int, size_t, long)> mmap;    // vide si refuse
    std::function<void (void*, size_t)> munmap;
    std::function<int (int, int)> poll;               // 1 : une image attend ; 0 : pas encore ; -1 : debranchee
};
Calls& calls();
video::FramePtr fromYuyv (const uchar* d, int w, int h, int step);
video::FramePtr fromJpeg (const uchar* d, int bytes);
}
