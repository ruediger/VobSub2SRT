/*
 *  VobSub2SRT is a simple command line program to convert DVD subtitles
 *  into .srt text subtitles by using OCR (tesseract). See README.
 *
 *  version.h++ Copyright (C) 2026 Christopher Ogloff <chris.ogloff@gmail.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef _VERSION_H_
#define _VERSION_H_

#include <string>

#define _VOBSUB2SRT_VERSION_ "2.0.0-rc7"

// Display Tesseract/FFmpeg version info and relevant environment status.
// tess_user_dir is the value of --tesseract-data (empty if unset).
// Returns 0 on success, non-zero if Tesseract could not be initialized.
int version_info(const std::string& tess_user_dir);

#endif
