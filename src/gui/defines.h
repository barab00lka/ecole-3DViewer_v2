#ifndef GUI_DEFINES_H_
#define GUI_DEFINES_H_
#include <controller/scene_controller.h>
#include <gdk/gdk.h>
namespace ec::view {

using ColorTarget = ec::ctl::ColorTarget;
using kAxis = ec::ctl::Axis;

static constexpr guint kHideHudKey = GDK_KEY_i;
static constexpr size_t kRaytraceMaxWidth = 1920;
static constexpr size_t kRaytraceMaxHeight = 1440;
static constexpr char kDefaultConfig[] = "3DViewer.json";
static constexpr int kGifFps = 10;
static constexpr int kGifDurationSeconds = 5;
static constexpr int kGifTotalFrames = kGifDurationSeconds * kGifFps;
static constexpr int kGifFrameIntervalMs = 1000 / kGifFps;
static constexpr int kGifFrameIntervalCs = 100 / kGifFps;
static constexpr int kAutoSaveIntervalMs = 5000;
static constexpr float kPanFactor = 0.001f;
static constexpr float kRotFactor = 0.005f;
// Padding / spacing for gui widgets.
static constexpr int kWidgetMargin = 8;   // outer margin of a top-level widget
static constexpr int kFrameMargin = 6;    // margin inside a Gtk::Frame
static constexpr int kWidgetSpacing = 6;  // vertical gap between sections
static constexpr int kFieldSpacing =
    4;  // gap between widgets in a row / column
}  // namespace ec::view
#endif
