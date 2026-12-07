#!/bin/bash
# -*- mode:sh; coding:utf-8; -*-
#
#  Bash completions for vobsub2srt(1).
#
#  Copyright (C) 2010-2016 Rüdiger Sonderfeld <ruediger@c-plusplus.de>
#  Copyright (C) 2026 Christopher Ogloff <chris.ogloff@gmail.com> (libav implementation)
#
#  This program is free software: you can redistribute it and/or modify
#  it under the terms of the GNU General Public License as published by
#  the Free Software Foundation, either version 3 of the License, or
#  (at your option) any later version.
#
#  This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#  GNU General Public License for more details.
#
#  You should have received a copy of the GNU General Public License
#  along with this program.  If not, see <http://www.gnu.org/licenses/>.
#

_vobsub2srt() {
    local cmd cur prev tmp arg f
    cmd=${COMP_WORDS[0]}
    _get_comp_words_by_ref cur prev

    # Full list of current options (long form + short form). Keep in sync with --help.
    local flags=(
        "--output" "-o"
        "--raw-output" "-r"
        "--show" "-s"
        "--dump-pgm"
        "--dump-png"
        "--force" "-f"
        "--verbose"
	"--version" "-v"
        "--ifo"
        "--lang" "-l"
        "--langlist"
        "--index" "-i"
        "--no-regex" "-x"
        "--dvd" "-d"
        "--title" "-t"
	"--probesize" "-p"
        "--tesseract-lang"
        "--tesseract-data"
        "--blacklist" "-b"
        "--y-threshold" "-y"
        "--min-width"
        "--min-height"
	"--help" "-h"
    )

    case $prev in
        --ifo)
            _filedir '(ifo|IFO)'
            return 0
            ;;
        --lang|-l)
            # Offer the languages present in the input file.
            _get_first_arg
            tmp=$( "$cmd" --langlist -- "$arg" 2>/dev/null | sed -E -e '/Languages:/d; s/^[[:digit:]]+: //' )
            COMPREPLY=()
            for f in $tmp; do
                [[ "$f" == "$cur"* ]] && COMPREPLY+=( "$f" )
            done
            return 0
            ;;
        --tesseract-data)
            _filedir -d
            return 0
            ;;
    esac

    case $cur in
        -*)
            # Filter the option list by prefix. Done manually (rather than via
            # compgen) so it stays correct across bash versions even when the
            # word being completed is itself dash-prefixed.
            COMPREPLY=()
            for f in "${flags[@]}"; do
                [[ "$f" == "$cur"* ]] && COMPREPLY+=( "$f" )
            done
            ;;
        *)
            # Subtitle pair (.idx/.sub) or media containing subtitles.
            _filedir
            ;;
    esac

    return 0
} &&
complete -F _vobsub2srt vobsub2srt
