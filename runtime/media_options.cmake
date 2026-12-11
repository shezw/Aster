# Aster | A S T E R | Compile-time Media Solution Tiers | 2026-12-09
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
#
# Compile-time footprint & capability tier controls:
#   USE_AUDIO_SOLUTION = NONE | TINY | MID | FULL  (default: TINY)
#   USE_VIDEO_SOLUTION = NONE | TINY | MID | FULL  (default: TINY)
#
#   TINY : Minimal single-track footprint (raw PCM/WAV/ADPCM/MP3 hooks, single
#          active audio/video track, rounded-corner hole-punching, no multi-track
#          software mixer compiled in).
#   MID  : Multi-track & extended format reservation (compiles optional
#          AsterAudioMixer helper, multi-track/multi-surface slots, snapshot).
#   FULL : Full capability tier reservation for desktop/high-end Linux providers.

set(USE_AUDIO_SOLUTION "TINY" CACHE STRING "Audio solution tier: NONE, TINY, MID, FULL")
set_property(CACHE USE_AUDIO_SOLUTION PROPERTY STRINGS NONE TINY MID FULL)

set(USE_VIDEO_SOLUTION "TINY" CACHE STRING "Video solution tier: NONE, TINY, MID, FULL")
set_property(CACHE USE_VIDEO_SOLUTION PROPERTY STRINGS NONE TINY MID FULL)

function(aster_resolve_media_tier var_name out_level out_norm)
  string(TOUPPER "${${var_name}}" _val)
  if(_val STREQUAL "NONE" OR _val STREQUAL "OFF" OR _val STREQUAL "0")
    set(${out_level} 0 PARENT_SCOPE)
    set(${out_norm} "NONE" PARENT_SCOPE)
  elseif(_val STREQUAL "TINY")
    set(${out_level} 1 PARENT_SCOPE)
    set(${out_norm} "TINY" PARENT_SCOPE)
  elseif(_val STREQUAL "MID")
    set(${out_level} 2 PARENT_SCOPE)
    set(${out_norm} "MID" PARENT_SCOPE)
  elseif(_val STREQUAL "FULL")
    set(${out_level} 3 PARENT_SCOPE)
    set(${out_norm} "FULL" PARENT_SCOPE)
  else()
    message(FATAL_ERROR "Invalid ${var_name}='${${var_name}}'. Expected one of: NONE, TINY, MID, FULL")
  endif()
endfunction()

aster_resolve_media_tier(USE_AUDIO_SOLUTION ASTER_AUDIO_SOLUTION_LEVEL ASTER_AUDIO_SOLUTION_NAME)
aster_resolve_media_tier(USE_VIDEO_SOLUTION ASTER_VIDEO_SOLUTION_LEVEL ASTER_VIDEO_SOLUTION_NAME)

message(STATUS "Aster media tiers: USE_AUDIO_SOLUTION=${ASTER_AUDIO_SOLUTION_NAME} (${ASTER_AUDIO_SOLUTION_LEVEL}), USE_VIDEO_SOLUTION=${ASTER_VIDEO_SOLUTION_NAME} (${ASTER_VIDEO_SOLUTION_LEVEL})")

target_compile_definitions(aster PUBLIC
  ASTER_AUDIO_SOLUTION=${ASTER_AUDIO_SOLUTION_LEVEL}
  ASTER_VIDEO_SOLUTION=${ASTER_VIDEO_SOLUTION_LEVEL}
)

# Optional multi-track integer mixer is only compiled in MID / FULL tiers so
# TINY builds keep minimum flash/RAM footprint.
if(ASTER_AUDIO_SOLUTION_LEVEL GREATER_EQUAL 2)
  target_sources(aster PRIVATE "${aster_root}/src/core/audio_mixer.c")
endif()
