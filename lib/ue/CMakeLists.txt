# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# The top-level CMakeLists.txt skips RealtimeSanitizer silently when the compiler lacks it; a UE build stops instead.
if (ENABLE_RTSAN AND NOT HAVE_RTSAN)
    message(FATAL_ERROR "ENABLE_RTSAN is ON but ${CMAKE_CXX_COMPILER} does not accept -fsanitize=realtime "
                        "(clang 20 or newer is needed)")
endif ()

add_subdirectory(support)
