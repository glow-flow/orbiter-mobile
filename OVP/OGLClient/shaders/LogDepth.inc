// See Logarithmic Depth Buffer from https://outerra.blogspot.com/2012/11/maximizing-depth-buffer-range-and.html

#define VS_LOGZ() max(1e-6, gl_Position.w + 1.0)
#define FS_LOGZ(x) (log2(max(x, 1e-6)) * 0.02736636324) // 1.0 / log2(1e11 + 1.0), must match farplane in OGLCamera.cpp
