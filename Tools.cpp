#include "Tools.h"
#include "BakeTools.h"
#include "Channel.h"
#include "Image.h"
#include "Softbox.h"
#include "Tune.h"
#include "Register.h"
#include "Camera.h"
#include "PartFit.h"
#include <fstream>
#include <cstdlib>
#include <filesystem>
#include <algorithm>
#include <fstream>

using json = nlohmann::json;

namespace ooidget_ui::tools {

namespace {
json str() { return { { "type", "string" } }; }
json num() { return { { "type", "number" } }; }
json tool(const char* name, const char* about, json props, json required = json::array())
{
    return { { "name", name }, { "description", about }, { "inputSchema", { { "type", "object" }, { "properties", props }, { "required", required } } } };
}
const char* kStudio[] = { "bake_set", "bake_state", "studio_profile", "layer_select", "layer_op", "layer_add", "layer_remove", "file_open", "library_export", "ui_lock", "photo_tune", "photo_compare", "studio_state", "project_open", "project_new", "component_get", "component_select", "component_set", "component_new", "param_set", "view_set", "capture", "render" };
}

json list()
{
    json all = json::array({
        tool("studio_state", "The open editor: its project folder, components, resources, the selected component and the bench's view.", json::object()),
        tool("project_open", "Opens a project folder in the editor (components/*.json, resources/).", { { "path", str() } }, { "path" }),
        tool("project_new", "Makes a new project at path (inside it, as \"New project\", when the folder holds other things): components/, library/, resources/, rigs/studio.json (a default light), project.json and one component to start from - then opens it. Refused while the open project has unsaved changes.", { { "path", str() } }, { "path" }),
        tool("component_get", "A component's definition (its part: relief layers, materials; its rig: the lights). name: default the selected one.", { { "name", str() } }),
        tool("component_select", "Opens a component on the editor's bench.", { { "name", str() } }, { "name" }),
        tool("component_set", "Writes a component's definition (saved to components/<name>.json) and shows it. Definition: { part: { ext, soften, material, relief: [ { shape, w, h, round, raise, dome, dish, mode, material, name } ] }, rig: { ambient, environment, lights: [ { az, el, w, h, intensity, size, radiance } ] } }.", { { "name", str() }, { "definition", { { "type", "object" } } } }, { "name", "definition" }),
        tool("component_new", "Creates a component (the same fields as component_set).", { { "name", str() }, { "definition", { { "type", "object" } } } }, { "name" }),
        tool("param_set", "Sets one number of a component by its JSON pointer (\"/part/relief/1/raise\", \"/rig/lights/0/intensity\"); save: write the file too.", { { "name", str() }, { "path", str() }, { "value", num() }, { "save", { { "type", "boolean" } } } }, { "path", "value" }),
        tool("studio_profile", "The editor's profile: timings by name (frame.paint, render.<kind>, load.library: last, mean, worst ms, count), frames a second, CPU (% of a core since the last ask), memory (MB), cached images. reset: start afresh.", { { "reset", { { "type", "boolean" } } } }),
        tool("layer_select", "Picks a layer of the selected component (its properties shown, the tools on it).", { { "index", { { "type", "integer" } } } }, { "index" }),
        tool("layer_op", "A designer's move on a layer, recorded in its ops as a drag records it (the last of the same kind added to): op translate (x, y units), scale (x, y factors), rotate (deg).", { { "index", { { "type", "integer" } } }, { "op", str() }, { "x", num() }, { "y", num() }, { "deg", num() } }, { "op" }),
        tool("layer_add", "Adds a point to a turned part's profile curve: a layer at height (between two layers), its formula's numbers and place blended from the two round it - the wall keeps its shape until it is moved. The open component.", { { "height", num() } }, { "height" }),
        tool("layer_remove", "Removes a layer (a point of the profile curve): index (default the picked one). A loft keeps two at least.", { { "index", { { "type", "integer" } } } }, {}),
        tool("library_export", "Exports library entries for reuse outside the editor: names (\"materials.painted\") and every entry the components named in uses refer to (their layers' and plate's \"use\") written into a JSON file (into) at pointer (default /bake/library) - an app's front then draws them by name, as the editor does. The file's own entries of those names are replaced.", { { "names", { { "type", "array" } } }, { "uses", { { "type", "array" } } }, { "into", str() }, { "pointer", str() } }, { "into" }),
        tool("ui_lock", "Holds the user's mouse and keys off the editor while an agent tests it (every command does, for 15 s more; the window dimmed, \"Input Disabled\" shown): on, seconds; on false gives it back at once.", { { "on", { { "type", "boolean" } } }, { "seconds", num() } }),
        tool("file_open", "Opens a project file in a tab of the read-only code view: kind component or library, its name.", { { "kind", str() }, { "name", str() } }, { "name" }),
        tool("bake_set", "Bakes a turned part for playing (the Baked view, 4): path traced over a grid of leans and its ribs' phases, layered (a base and each phase's changed pixels), its marks painted live on the baked surface - on a worker; bake_state follows it. name: default the selected component; spec: { size (192), samples (64), leanMax (.15: the height's shift a unit up), leans (5 a side), phases (8 a rib), panel (true) }.", { { "name", str() }, { "spec", { { "type", "object" } } } }),
        tool("bake_state", "A bake's progress (running, done, total, error) and the selected part's bake set: its spec, its stats (frames, stored and full bytes, the share of pixels a rib frame changes, trace ms a frame) and the frame last played (its rib frame, the leans blended, ms).", json::object()),
        tool("view_set", "The bench's view: 0 composite, 1 layers, 3 3D, 4 baked (pitch, bakedYaw: degrees of lean; angle: its turn, degrees clockwise) (tilt, yaw: degrees; shading: 0 wireframe, 1 solid, 2 shaded, 3 rendered; zoom).", { { "view", { { "type", "integer" } } }, { "tilt", num() }, { "yaw", num() }, { "shading", { { "type", "integer" } } }, { "zoom", num() } }),
        tool("capture", "Saves the editor's window as it shows to an image (BMP): what the agent's edits look like.", { { "path", str() } }),
        tool("render", "Renders a component alone with the baker (size x size pixels, over background \"#rrggbb\") to a BMP.", { { "name", str() }, { "size", { { "type", "integer" } } }, { "path", str() }, { "background", str() } }),
        tool("photo_compare", "Compares a component with a photograph: rendered at the photo's scale (scale: photo pixels a unit) over the photo's plate (its region's border, or background \"#rrggbb\"), aligned (search: pixels), then its error in levels (mean, p95, mean colours) and a side-by-side image (photo | render | difference: red brighter, blue darker) at out. photo: a path, or a file in the project's resources; centre: [x, y] the part's centre in the photo.", { { "name", str() }, { "photo", str() }, { "centre", { { "type", "array" }, { "items", num() } } }, { "scale", num() }, { "search", { { "type", "integer" } } }, { "background", str() }, { "out", str() }, { "zoom", { { "type", "integer" } } } }, { "photo", "centre" }),
        tool("photo_tune", "Tunes a component against a photograph: each parameter (params: [{ path: a JSON pointer such as /part/material/roughness, step, min, max }]) tried up and down in turn, kept when the aligned error falls, for rounds passes; ignore: [[x, y, w, h]] of the region left out (a label). The same photo, centre, scale as photo_compare. Applied live; save writes the file.", { { "name", str() }, { "photo", str() }, { "centre", { { "type", "array" }, { "items", num() } } }, { "scale", num() }, { "params", { { "type", "array" } } }, { "rounds", { { "type", "integer" } } }, { "ignore", { { "type", "array" } } }, { "save", { { "type", "boolean" } } } }, { "photo", "centre", "params" }),
    });
    for (const auto& b : bake::list()) all.push_back(b);   // (the baker's own: headless, any app registers them)
    return all;
}

bool isStudioTool(const std::string& name) { return std::find(std::begin(kStudio), std::end(kStudio), name) != std::end(kStudio); }

json call(const std::string& name, const json& args)
{
    if (isStudioTool(name)) {
        std::string reply, err;
        if (!channelCall("ooidget-studio", json{ { "method", name }, { "params", args } }.dump(), reply, err)) return { { "error", err + " - open editor" } };
        json r = json::parse(reply, nullptr, false);
        return r.is_discarded() ? json{ { "error", "bad reply from the editor" } } : r;
    }
    return bake::call(name, args);   // (the baker's own tools: headless)
}

}
