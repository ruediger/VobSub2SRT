/*
 *  VobSub2SRT is a simple command line program to convert DVD subtitles
 *  into .srt text subtitles by using OCR (tesseract). See README.
 *
 *  Copyright (C) 2010-2016 Rüdiger Sonderfeld <ruediger@c-plusplus.de>
 *  Copyright (C) 2026 Christopher Ogloff <chris.ogloff@gmail.com> (libav implementation)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

// Tesseract API headers
#include <tesseract/baseapi.h>

// standard libs
#include <chrono>
#include <climits>
#include <cerrno>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

// VobSub2SRT internals
#include "langcodes.h++" // conversion of ISO639-1 and 639-2 to ISO639-3 language codes for Tesseract
#include "cmd_options.h++" // option parsing
#include "time.hpp" // conversion of PTS values to HH/MM/SS/MS
#include "version.h++" // version information for libav* and Tesseract
#include "codec.hpp" // subtitle decoder logic
#include "filter_ocr.hpp" // image filtering + OCR step


// Version string for display
const char* verstr = _VOBSUB2SRT_VERSION_;


/** Prompt before overwriting an existing file.
 *  Returns true if it is OK to proceed (file absent, or user confirmed).
 *  When using the --force flag, the prompt is skipped and overwrites files.
 *
 *  had_error: set when a failure was a hard error (e.g. permission denied)
 *  rather than a user refusal */
static bool confirm_overwrite(const std::string& path, bool force = false,
                              bool* had_error = nullptr) {

  /* ec: Reports failures (e.g. permission denied, no free space)
     instead of a generic error message */
  std::error_code ec;
  bool exists = std::filesystem::exists(path, ec);
  if (ec) {
    /* If the file isn't readable, stop and show the system error. */
    std::cerr << "Could not open '" << path << "': "
              << ec.message() << "\n";
    if (had_error) *had_error = true;
    return false;
  }
  if (!exists || force) {
    return true;
  }
  std::cout << path << " already exists. Overwrite? [y/N]: ";
  std::string yn;
  if (!std::getline(std::cin, yn) || yn.empty() || (yn[0] != 'y' && yn[0] != 'Y')) {
    std::cerr << "Refusing to overwrite existing file.\n";
    return false;
  }

  return true;
}

/** Check if a language code is a placeholder/special ISO-639-3 code that has no
  * meaningful Tesseract counterpart (ambiguous/misc languages, or qaa-qtz range).
  */
static bool is_placeholder_lang(std::string const &lang) {
  return lang == "und" || lang == "unk" || lang == "mul" || lang == "mis" || lang == "zxx" ||
    (lang.length() == 3 && lang[0] == 'q' && lang[1] >= 'a' && lang[1] <= 't'); // qaa-qtz
}

/** Map a stream language tag to a Tesseract language code.
  * Returns nullopt for placeholders ("und" etc.) and unknown 2-letter codes.
  */
static std::optional<std::string> tess_lang_from_tag(std::string const &tag,
                                                     bool &placeholder)
{
  if(is_placeholder_lang(tag)) {
    placeholder = true;
    return std::nullopt;
  }
  if(tag.length() == 3) {
    // May be ISO 639-2/B ("fre") rather than ISO 639-3 ("fra").
    char const *const l = iso639_2_to_639_3(tag.c_str());
    return l ? std::string(l) : tag;
  }
  if(char const *const l = iso639_1_to_639_3(tag.c_str()))
    return std::string(l);
  return std::nullopt;
}

int main(int argc, char **argv) {
  bool show = false;
  bool dump_pgmfiles = false;
  bool dump_pngfiles = false;
  bool force_overwrite = false;
  bool verbose = false;
  bool version = false;
  bool no_regex = false;
  bool dvd = false;
  bool rawsrt = false;
  bool list_languages = false;
  std::string dvdtitle;
  std::string ifo_file;
  std::string subname;
  std::string lang;
  std::string outfile;
  std::string tess_lang_user;
  std::string blacklist;
  std::string tess_user_dir;
  int index = -1;
  int y_threshold = 64;
  int probe_mb = 200;

  auto time_s = std::chrono::steady_clock::now(); // Start runtime counter
  av_log_set_level(AV_LOG_WARNING); // Set libav warning level.

  {
    cmd_options opts;
    opts.
      add_option("output", outfile, "Set output filename to use, otherwise set to <subname>.<lang>.srt", 'o').
      add_option("raw-output", rawsrt, "Output raw SRT to stdout. Skips writing .srt file.", 'r').
      add_option("show", show, "Show subtitles being written.", 's').
      add_option("dump-pgm", dump_pgmfiles, "Save subtitles as sequential NetPBM image files (<subname>-0001.pgm etc.)").
      add_option("dump-png", dump_pngfiles, "Above, but in PNG format.").
      add_option("force", force_overwrite, "Overwrite existing output files without prompting.", 'f').
      add_option("verbose", verbose, "Debug prints to stderr, lots of terminal spam unless run with --version.").
      add_option("version", version ,"Print version and exit. Add --verbose to see environment info.", 'v').
      add_option("ifo", ifo_file, "IFO file for subtitle palette extraction (e.g., VIDEO_TS.IFO or VTS_01_0.IFO)").
      add_option("lang", lang, "Language to select. Cannot be combined with --index.", 'l').
      add_option("langlist", list_languages, "List languages and exit").
      add_option("index", index, "Subtitle index", 'i').
      add_option("no-regex", no_regex, "Disables attempts to filter musical notes that are misrecognized by Tesseract.", 'x').
      add_option("dvd", dvd, "Treat the input as a DVD disc or ISO image (forces the dvdvideo demuxer and selects title 1).\n\t\t\t\tCurrently, discs must use the --output argument in addition to this.", 'd').
      add_option("title", dvdtitle, "Override the default DVD title selection in case it is incorrect.", 't').
      add_option("probesize", probe_mb, "Amount of data to probe (in MB) when locating subtitles. Default: 200.\n\t\t\t\tIncrease for discs whose subtitles start late in the title.", 'p').
      add_option("tesseract-lang", tess_lang_user, "ISO-639-3 language code for Tesseract if not detected (e.g. eng, deu, fra, etc.)").
      add_option("tesseract-data", tess_user_dir, "Path to Tesseract data (e.g. you have tessdata_best traineddata files in a custom directory).").
      add_option("blacklist", blacklist, "Character blacklist to improve the OCR (e.g. \"|\\/`_~<>\" to avoid common misreads).\n\t\t\t\tNote that VobSub2SRT automatically blacklists \"\\/|\". Use --blacklist \"\" to disable it.", 'b').
      add_option("y-threshold", y_threshold, "Y (luminance) threshold below which colors are treated as black (0-255). Default: 64.\n\t\t\t\tSetting this to any other value forces luma-threshold binarization instead of automatic palette-based classification.\n\t\t\t\tUseful for titles where auto-detection misbehaves. You may also want the title's IFO file passed with this argument.", 'y').
    add_option("min-width", min_width, "Minimum width in pixels to consider a subpicture for OCR. Default: 8").
      add_option("min-height", min_height, "Minimum height in pixels to consider a subpicture for OCR. Default: 8");

    opts.add_unnamed(subname, "subname", nullptr);
    std::cerr << "VobSub2SRT version " << verstr << "\n\n";
    if(!opts.parse_cmd(argc, argv)) {
      // Check opts.error; --help sets exit but not error
      if (opts.error) {
	// Actual parsing error occurred
        return 1;
      } else {
	// Exit cleanly after showing help
	return 0;
      }
    }
  }

  /* Verify required libavfilter filters exist before doing any work.
     These are built-in filters, so this should never fail on a standard build. */
  if (check_required_filters() != 0) {
    return 1;
  }

  // Display version and environment information
  if (version) {
    if (verbose)
      return version_info(tess_user_dir);
    return 0;
  }

  // Display non-default Y threshold
  if (y_threshold != 64) {
    std::cerr << "Using Y palette threshold: " << y_threshold << "\n";
  }

  // Open the container/media, subtitle stream, and IFO if provided
  int subtitle_stream_index = -1;
  AVFormatContext* avfctx = open_subtitles(subname, ifo_file, subtitle_stream_index, dvd, dvdtitle.c_str(), probe_mb);
  if (!avfctx) return 1;

  // List languages and exit
  if(list_languages) {
    std::cout << "Languages:\n";
    for(size_t i = 0; i < avfctx->nb_streams; ++i) {
      if (avfctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE && avfctx->streams[i]->codecpar->codec_id == 94208) {
        std::string id = get_id(avfctx, static_cast<unsigned>(i));
        std::cerr << i << ": " << (id.empty() ? "Unknown id. Try setting the --index argument to what this looks like it should be\n"
				   "and specify a Tesseract language code with --tesseract-lang <langcode>.\n"
				   "This is not guaranteed to work, but you could try remultiplexing the file to fix it.\n" : id.c_str()) << '\n';
      }
    }
    dec_close(avfctx);
    return 0;
  }

  // Handle stream IDs and language
  if(!lang.empty() && index >= 0) {
    std::cerr << "Setting both lang and index not supported.\n";
    dec_close(avfctx);
    return 1;
  }

  // Default OCR language to eng unless overridden by user or inferred from selected subtitle track.
  std::string tess_lang_str = tess_lang_user.empty() ? "eng" : tess_lang_user;

  // Track if encountering a placeholder language code
  bool placeholder_lang_used = false;

  if(!lang.empty()) {
    int const stream_idx = set_from_lang(avfctx, lang.c_str());
    if(stream_idx < 0) std::cerr << "No matching language for '" << lang << "' found! (Trying to use default)\n";
    else subtitle_stream_index = stream_idx;
  } else if(index >= 0) {
    if(static_cast<unsigned>(index) >= avfctx->nb_streams) {
      std::cerr << "Index argument out of range: " << index << " (" << avfctx->nb_streams << ")\n";
      dec_close(avfctx);
      return 1;
    }
    subtitle_stream_index = index;
  }

  // Derive the Tesseract language from the selected stream unless the user set one.
  if(tess_lang_user.empty() && subtitle_stream_index >= 0) {
    std::string const tag = get_id(avfctx, static_cast<unsigned>(subtitle_stream_index));
    if(auto const t = tess_lang_from_tag(tag, placeholder_lang_used))
      tess_lang_str = *t;
  }
  char const *tess_lang = tess_lang_str.c_str();

  // Get codec context for the subtitle stream
  AVStream* stream = avfctx->streams[subtitle_stream_index];
  if (verbose) {
    std::cerr << "Subtitle stream codec_id=" << stream->codecpar->codec_id 
	      << " (" << avcodec_get_name(stream->codecpar->codec_id) << ")\n";
  }

  if (stream->codecpar->codec_id != 94208) {
    dec_close(avfctx);
    std::cerr << "Not a supported subtitle stream (dvdsub only). Try using the --langlist option to find one.\n";
    return 1;
  }

  // Notify if IFO palette is used
  if (!ifo_file.empty()) {
    std::cerr << "Using IFO file for palette: " << ifo_file << "\n";
  }

  // Open the subtitle decoder (implemented in codec.cpp)
  AVCodecContext* spu = dec_open(avfctx, subtitle_stream_index, ifo_file);
  if (!spu) {
    std::cerr << "Failed to open subtitle decoder\n";
    dec_close(avfctx);
    return 1;
  }

  // Init Tesseract
  tesseract::TessBaseAPI tess_api;
  const char* tess_data_path = tess_user_dir.empty() ? nullptr : tess_user_dir.c_str();
  if(tess_api.Init(tess_data_path, tess_lang, tesseract::OEM_LSTM_ONLY) == -1) {
    std::cerr << "Failed to initialize Tesseract OCR.\n";
    avcodec_free_context(&spu);
    dec_close(avfctx);
    return 1;
  }

  // Set page segmentation mode to PSM_SINGLE_BLOCK (6)
  tess_api.SetPageSegMode(tesseract::PSM_SINGLE_BLOCK);

  std::string tessdata_path = tess_api.GetDatapath(); // just a test at the moment.

  // Set blacklist if not empty, otherwise strip the most common OCR failures                                                   
  if(!blacklist.empty()) {
    tess_api.SetVariable("tessedit_char_blacklist", blacklist.c_str());
  } else if (blacklist.empty()) {
    tess_api.SetVariable("tessedit_char_blacklist", "\\/|");
  }

  // Open srt output file - strip only the last extension (container format)
  std::string srt_filename;
  if(!outfile.empty()) {
    // Use user-provided output filename
    srt_filename = outfile;
  } else {
    // Default: <subname>.<lang>.srt
    std::string base_name = subname;
    size_t last_sep = base_name.find_last_of('/');
    size_t last_dot = base_name.find_last_of('.');
    /* Strip only a trailing extension (container format), i.e. a dot that comes
       after the last path separator. Inputs without one (e.g. /dev/sr0) keep
       their full name instead of being mangled into their parent directory. */
    if (last_dot != std::string::npos && (last_sep == std::string::npos || last_dot > last_sep)) {
      base_name = base_name.substr(0, last_dot);
    }
    // Append language code to filename
    srt_filename = base_name + "." + std::string(tess_lang) + ".srt";
  }

  // Determine dump format based on user options
  DumpFormat dump_format = DumpFormat::NONE;
  if (dump_pngfiles) {
    dump_format = DumpFormat::PNG;
  } else if (dump_pgmfiles) {
    dump_format = DumpFormat::PGM;
  }

  /* Ask user if images are to be overwritten while still writing the SRT
     unless --force is set. With --raw-output nothing is written to a file,
     so skip the overwrite prompt entirely. */
  bool had_error = false;
  bool write_srt = !rawsrt && confirm_overwrite(srt_filename, force_overwrite, &had_error);

  if (dump_format != DumpFormat::NONE) {
    std::string ext = (dump_format == DumpFormat::PNG) ? "png" : "pgm";
    std::string first_img = subname + "-0001.";
    if (std::strlen(tess_lang) > 0) {
      first_img += tess_lang;
      first_img += '.';
    }
    first_img += ext;
    if (!confirm_overwrite(first_img, force_overwrite, &had_error)) {
      std::cout << "Skipping image dump.\n";
      dump_format = DumpFormat::NONE;
    }
  }

  if (!write_srt && dump_format == DumpFormat::NONE && !rawsrt) {
    /* If no error state but the user answered other than Y/y to overwrite,
       say so and quit. */
    if (!had_error) {
      std::cerr << "Nothing to write (SRT and image outputs were skipped). Exiting.\n";
    }
    return 1;
  }

  std::ofstream srtout;
  if (write_srt) {
    srtout.open(srt_filename);
    if (!srtout.is_open()) {
      // Capture errno on failure, report it and exit.
      const int error = errno;
      std::cerr << "Could not open .srt file for writing: "
                << std::strerror(error) << " (" << srt_filename << ")\n";
      return 1;
    }
  }

  /* Decode every subtitle packet, derive its timing, and run OCR (with any
     requested image dumping). The write-out pass below fixes end_pts where the
     decoder did not provide an explicit end time. */

  /* Could take a minute, especially for subtitles in containers and DVDs. Try not to appear hung. */
  std::cerr << "Please wait. Filtering and recognizing text...\n";
  std::vector<sub_text_t> conv_subs = process_subtitles(avfctx, subtitle_stream_index,
							spu, stream, tess_api, y_threshold,
							dump_format, subname, tess_lang, show, verbose, no_regex);

  // Write the file, fixing end_pts where needed
  if (write_srt || rawsrt) {
    for(unsigned i = 0; i < conv_subs.size(); ++i) {
      if(conv_subs[i].end_pts == UINT64_MAX) {
        if(i+1 < conv_subs.size()) {
          // Use next subtitle's start time as this subtitle's end time
          conv_subs[i].end_pts = conv_subs[i+1].start_pts;
        } else {
	  /* Add a reasonable default duration (~2 seconds in 90kHz = 180000 ticks)
	     This isn't quite the best way to do it, as the end pts could
	     be past the next subtitle's start pts. */
          conv_subs[i].end_pts = conv_subs[i].start_pts + 180000;
        }
      }

      if (!rawsrt) {
	srtout << i+1 << "\n" << pts2srt(conv_subs[i].start_pts) << " --> "
	       << pts2srt(conv_subs[i].end_pts) << "\n"
	       << conv_subs[i].text.get() << "\n";
      } else {
	std::cout << i+1 << "\n" << pts2srt(conv_subs[i].start_pts) << " --> "
		  << pts2srt(conv_subs[i].end_pts) << "\n"
		  << conv_subs[i].text.get() << "\n";
      }
    }
  }

  // Free Tesseract, avcodec and avformat's memory
  tess_api.End();
  avcodec_free_context(&spu);
  dec_close(avfctx);

  auto time_f = std::chrono::steady_clock::now();
  std::chrono::duration<double> elapsed = time_f - time_s;
  if (dump_pngfiles && dump_format == DumpFormat::PNG && write_srt) {
    std::cerr << "Wrote images to '" << subname << "-####." << tess_lang << ".png.'\n";
  }
  if (dump_pgmfiles && dump_format == DumpFormat::PGM) {
    std::cerr << "Wrote images to '" << subname << "-####." << tess_lang << ".pgm.'\n";
  }
  if (rawsrt) {
    std::cerr << "Wrote subtitles to stdout, " << elapsed.count() << " seconds elapsed.\n";
  } else if (write_srt) {
    std::cerr << "Wrote subtitles to '" << srt_filename << "', " << elapsed.count() << " seconds elapsed.\n";
  } else {
    std::cerr << "Skipped subtitles (existing file). " << elapsed.count() << " seconds elapsed.\n";
  }

  // Warn if a placeholder language code was used, and instruct the user
  if(placeholder_lang_used) {
    std::cerr << "\nWARNING: The subtitle track had a placeholder/unknown language code.\n"
              << "If the OCR results look wrong, please specify the correct language with --tesseract-lang\n"
              << "See --help for more information.\n";
  }

  return 0;
}
