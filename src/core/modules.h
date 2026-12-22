// Single translation unit, order matters.
#pragma once
#include "printer/printer.h"
#include "platform/canvas.h"
#ifdef _WIN32
#include "platform/win32/platform.c"
#include "platform/win32/canvas.c"
#else
#include "platform/linux/platform.c"
#include "platform/linux/canvas.c"
#endif
#include "printer/paper.c"
#include "network/stream.c"
#include "printer/line.c"
#include "printer/image.c"
#include "printer/barcode.c"
#include "printer/escpos.c"
#include "network/server.c"
#include "core/profile.c"
#include "core/view.c"
