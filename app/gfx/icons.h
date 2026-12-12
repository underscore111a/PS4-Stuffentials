// PS4 Stuffentials - vector icon set (drawn from a 24 unit grid).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "gfx/canvas.h"

namespace stf {

enum class Icon {
  None,
  Home, Globe, Play, Pause, Stop, Folder, Download, Upload, Cpu, Wifi, Refresh, Settings,
  Search, ChevronLeft, ChevronRight, ChevronUp, ChevronDown, Close, Plus, Check, Trash, Copy,
  Edit, SkipBack, SkipNext, Shuffle, Repeat, Volume, VolumeMute, Music, External, Star, Clock,
  Info, ArrowUp, ArrowDown, ArrowRight, File, FileAudio, FileVideo, FileImage, FileArchive,
  Alert, CheckCircle, XCircle, Lock, Grid, List, Wrench, Signal, Shield, Disc, CloudDownload,
  Terminal, Activity, Disk, Eye, Hash, Gamepad, Keyboard, Mouse, Link, Bookmark, History,
  SortAsc, Fullscreen, Power, Sparkle
};

// Draws `icon` centred in `box` using a stroke of `stroke` pixels.
void drawIcon(Canvas& canvas, Icon icon, const Rect& box, Color color, float stroke = 2.0f);

Icon fileIconFor(const std::string& extension);
Icon iconForOption(const std::string& name);

}  // namespace stf
