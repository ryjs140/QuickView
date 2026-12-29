#pragma once
#include <cstddef>
#include <cstdint>

namespace GeekIcons {

// Packed, filled paths. Direct2D uses even-odd fill on a 30000-unit square.
#pragma pack(push, 1)
struct IconPathCommand {
    char type; // M, L, B (cubic Bezier), Z
    std::int16_t x1, y1, x2, y2, x3, y3;
};
#pragma pack(pop)

struct VectorIcon {
    const IconPathCommand* commands;
    std::size_t count;
};

using IconGlyph = const VectorIcon*;

// Permanent identities shared with the toolbar and its geometry cache.
extern const IconGlyph Open;
extern const IconGlyph Delete;
extern const IconGlyph Copy;
extern const IconGlyph Link;
extern const IconGlyph Save;
extern const IconGlyph Transform;
extern const IconGlyph Flip;
extern const IconGlyph Eye;
extern const IconGlyph Compare;
extern const IconGlyph Close;
extern const IconGlyph Check;
extern const IconGlyph Chevron;
extern const IconGlyph ChevronLeft;
extern const IconGlyph ComboUp;
extern const IconGlyph ComboDown;
extern const IconGlyph Info;
extern const IconGlyph Pin;
extern const IconGlyph Unpin;
extern const IconGlyph Gallery;
extern const IconGlyph Camera;
extern const IconGlyph Lock;
extern const IconGlyph Unlock;
extern const IconGlyph Warning;

// Context menus
extern const IconGlyph Rename;
extern const IconGlyph Edit;
extern const IconGlyph OpenWith;
extern const IconGlyph Image;
extern const IconGlyph Crop;
extern const IconGlyph SuperResolution;
extern const IconGlyph AiAction;
extern const IconGlyph Explorer;
extern const IconGlyph Folder;
extern const IconGlyph Print;
extern const IconGlyph Undo;
extern const IconGlyph Color;
extern const IconGlyph SoftProof;
extern const IconGlyph Wallpaper;
extern const IconGlyph FixExt;
extern const IconGlyph Sort;
extern const IconGlyph Navigation;
extern const IconGlyph Settings;
extern const IconGlyph NewWindow;
extern const IconGlyph Overlay;
extern const IconGlyph RotateLeft;

// Settings and window controls
extern const IconGlyph Visuals;
extern const IconGlyph Control;
extern const IconGlyph Plugins;
extern const IconGlyph Refresh;
extern const IconGlyph Advanced;
extern const IconGlyph Back;
extern const IconGlyph Star;
extern const IconGlyph Minimize;
extern const IconGlyph Maximize;
extern const IconGlyph Restore;
extern const IconGlyph Expand;
extern const IconGlyph Collapse;

// Photo metadata
extern const IconGlyph Document;
extern const IconGlyph Ruler;
extern const IconGlyph Disk;
extern const IconGlyph Calendar;
extern const IconGlyph Lightning;
extern const IconGlyph Aperture;
extern const IconGlyph Focus;
extern const IconGlyph Sun;
extern const IconGlyph DynamicRange;
extern const IconGlyph BitDepth;
extern const IconGlyph Transfer;
extern const IconGlyph Gamut;
extern const IconGlyph SunDim;
extern const IconGlyph Pipeline;
extern const IconGlyph Gauge;
extern const IconGlyph Display;
extern const IconGlyph GainMap;
extern const IconGlyph Scales;
extern const IconGlyph Blend;
extern const IconGlyph Bulb;
extern const IconGlyph Temperature;
extern const IconGlyph Meter;
extern const IconGlyph Application;
extern const IconGlyph FilmStrip;
extern const IconGlyph BarChart;
extern const IconGlyph LineChart;

// Command, export and print controls
extern const IconGlyph Terminal;
extern const IconGlyph ArrowRight;
extern const IconGlyph CheckSquare;
extern const IconGlyph Dot;

// Brand artwork
extern const VectorIcon Logo_st5Vector;
extern const VectorIcon Logo_st3Vector;
extern const VectorIcon Logo_st1Vector;
extern const VectorIcon Logo_st0Vector;
extern const VectorIcon Logo_st4Vector;
extern const VectorIcon Logo_st2Vector;

} // namespace GeekIcons

namespace Icons = GeekIcons;
