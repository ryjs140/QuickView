#include "pch.h"
#include "GeekIconLibrary.h"
#include "ToolbarIcons.h"

namespace GeekIcons {

// Share the actual toolbar paths (including QuickView's split comparison mark).
// The renderer caches geometries by VectorIcon address.
constinit const IconGlyph Open = ToolbarIcons::Open;
constinit const IconGlyph Delete = ToolbarIcons::Delete;
constinit const IconGlyph Copy = ToolbarIcons::Copy;
constinit const IconGlyph Link = ToolbarIcons::Link;
constinit const IconGlyph Save = ToolbarIcons::Save;
constinit const IconGlyph Transform = ToolbarIcons::Transform;
constinit const IconGlyph Flip = ToolbarIcons::Flip;
constinit const IconGlyph Eye = ToolbarIcons::Eye;
constinit const IconGlyph Compare = ToolbarIcons::CompareToggle;
constinit const IconGlyph Close = ToolbarIcons::ExitToolbar;
constinit const IconGlyph Check = ToolbarIcons::Check;
constinit const IconGlyph Chevron = ToolbarIcons::Chevron;
constinit const IconGlyph ChevronLeft = ToolbarIcons::ChevronLeft;
constinit const IconGlyph ComboUp = ToolbarIcons::ComboUp;
constinit const IconGlyph ComboDown = ToolbarIcons::ComboDown;
constinit const IconGlyph Info = ToolbarIcons::Info;
constinit const IconGlyph Pin = ToolbarIcons::Pin;
constinit const IconGlyph Unpin = ToolbarIcons::Unpin;
constinit const IconGlyph Gallery = ToolbarIcons::Gallery;
constinit const IconGlyph Camera = ToolbarIcons::Raw;
constinit const IconGlyph Lock = ToolbarIcons::Lock;
constinit const IconGlyph Unlock = ToolbarIcons::Unlock;
constinit const IconGlyph Warning = ToolbarIcons::Warning;

#include "AppIconPaths.inc"

} // namespace GeekIcons
