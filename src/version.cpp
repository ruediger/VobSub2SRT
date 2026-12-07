/*
 *  VobSub2SRT is a simple command line program to convert DVD subtitles
 *  into .srt text subtitles by using OCR (tesseract). See README.
 *
 *  version.cpp Copyright (C) 2026 Christopher Ogloff <chris.ogloff@gmail.com>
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

#include "version.h++"

#include <cstdlib>
#include <iostream>
#include <string>

// Tesseract API headers
#include <tesseract/baseapi.h>
#include <tesseract/version.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
}

// Version information for Tesseract and FFmpeg libraries.

const std::string tess_ver = TESSERACT_VERSION_STR;
const char* av_info = av_version_info();
const unsigned avcodec_ver = avcodec_version();
const unsigned avfilt_ver = avfilter_version();
const unsigned avfmt_ver = avformat_version();
const unsigned avutil_ver = avutil_version();

int version_info(const std::string& tess_user_dir) {
  tesseract::TessBaseAPI temp_api;
  const char* tesspfx = std::getenv("TESSDATA_PREFIX");
  const char* omp_limit = std::getenv("OMP_THREAD_LIMIT");
  bool tessdata_env = (tesspfx != nullptr);

  if(temp_api.Init(nullptr, nullptr, tesseract::OEM_LSTM_ONLY) == -1) {
    std::cerr << "Failed to initialize Tesseract OCR.\n";
    return 1;
  }
  std::string tessdata_dir = temp_api.GetDatapath();
  std::cout << "Found Tesseract " << tess_ver << " with language data located at " << tessdata_dir << "\n\n";
  if (!tess_user_dir.empty()) {
    std::cout << "--tesseract-data set to: " << tess_user_dir << ", overriding $TESSDATA_PREFIX if set.\n\n";
  } else if (tessdata_env) {
    std::cout << "TESSDATA_PREFIX=" << tesspfx << "\n\n";
  } else
    std::cout << "--tesseract-data or TESSDATA_PREFIX unset. Using default Tesseract data directory.\n\n";

  if (omp_limit == nullptr) {
    std::cout << "OMP_THREAD_LIMIT unset. This environment variable limits the number of threads available to Tesseract.\n\n";
  } else
    std::cout << "OMP_THREAD_LIMIT=" << omp_limit << ". Limiting Tesseract to this number of threads.\n\n";
  temp_api.End();
  std::cout << "FFmpeg build: " << av_info << "\n\nFFmpeg library versions:\n" << "libavcodec "
            << AV_VERSION_MAJOR(avcodec_ver) << "." << AV_VERSION_MINOR(avcodec_ver) << "." << AV_VERSION_MICRO(avcodec_ver)
            << "\nlibavfilter " << AV_VERSION_MAJOR(avfilt_ver) << "." << AV_VERSION_MINOR(avfilt_ver) << "."
            << AV_VERSION_MICRO(avfilt_ver) << "\nlibavformat " << AV_VERSION_MAJOR(avfmt_ver) << "."
            << AV_VERSION_MINOR(avfmt_ver) << "." << AV_VERSION_MICRO(avfmt_ver) << "\nlibavutil "
            << AV_VERSION_MAJOR(avutil_ver) << "." << AV_VERSION_MINOR(avutil_ver) << "." << AV_VERSION_MICRO(avutil_ver) << '\n';
  return 0;
}
