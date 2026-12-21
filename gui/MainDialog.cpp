// main window of RePicturer, rebuilt from waifu2x-caffe-gui MainDialog.cpp

#include "MainDialog.h"
#include "ImageProbe.h"
#include "Tooltip.h"
#include "../common/formats.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <functional>
#include <sstream>
#include <numeric>
#include <set>
#include <stdlib.h>
#include <string.h>

#include "imgui_internal.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef MessageBox
#else
#include <unistd.h>
#endif

static const int MaxBatchSizeList = 20;  // Thread(s): 1-20, the same as the list
static const int MaxSplitSize = 512;     // Split size: 0-512
static const int MinCommonDivisor = 50;
static const int DefaultCommonDivisor = 128;
static const std::pair<int, int> DefaultCommonDivisorRange = {90, 140};

static const char* const CropSizeListName = "crop_size_list.txt";
static const char* const SettingFileName = "setting.ini";
static const char* const LangDir = "lang";
static const char* const LangListFileName = "lang/LangList.txt";
static const char* const MultiFileStr = "(Multi File)"; // shown translated (T)
static const char* const CropSeparator = "-----------------------";

enum { IconError = 0, IconInfo = 1, IconWarning = 2 };

// dialog units of the original Resource.rc -> pixels (MS Shell Dlg 8pt base units at 96 dpi)
static const float DLU_X = 1.5f;
static const float DLU_Y = 1.625f;

struct BuiltinModel
{
    const char* folder;
    const char* type;
    const char* langKey;
    const char* fallbackTitle;
    const char* name;
    int engine;
};

// best first; the outdated waifu2x-caffe vgg_7 models (RGB, Photo, Y, ukbench) are not shipped any more
// (any extra models-* folder still shows up at the end of the list)
static const BuiltinModel g_builtinModels[] = {
    {"models-realcugan-se", "realcugan-se", "ModelRealCUGAN_SE", "Real-CUGAN SE - illustration / anime (best)", "RealCUGAN-SE", EngineRealCUGAN},
    {"models-realcugan-pro", "realcugan-pro", "ModelRealCUGAN_Pro", "Real-CUGAN Pro - illustration / anime (sharper)", "RealCUGAN-Pro", EngineRealCUGAN},
    {"models-realcugan-nose", "realcugan-nose", "ModelRealCUGAN_NoSE", "Real-CUGAN NoSE - illustration, no denoise", "RealCUGAN-NoSE", EngineRealCUGAN},
    {"models-nmkd-superscale", "nmkd-superscale", "ModelNMKD_Superscale", "NMKD Superscale - photo / 3D render (natural detail)", "NMKD-Superscale", EngineRealESRGAN},
    {"models-nmkd-siax", "nmkd-siax", "ModelNMKD_Siax", "NMKD Siax - photo / 3D render (sharp detail)", "NMKD-Siax", EngineRealESRGAN},
    {"models-nomos8ksc", "nomos8ksc", "ModelNomos8kSC", "Nomos8kSC - photo, repairs JPEG / compression", "Nomos8kSC", EngineRealESRGAN},
    {"models-realesr-general-x4v3", "realesr-general-x4v3", "ModelRealESR_general_x4v3", "Real-ESRGAN General - photo (fast, adjustable denoise)", "RealESR-general-x4v3", EngineRealESRGAN},
    {"models-lsdir-compact", "lsdir-compact", "ModelLSDIR_Compact", "LSDIR Compact - photo / 3D render (fast, adjustable cleanup)", "LSDIR-Compact", EngineRealESRGAN},
    {"models-realesrnet-x4plus", "realesrnet-x4plus", "ModelRealESRNet_x4plus", "RealESRNet x4plus - photo / 3D render (faithful)", "RealESRNet-x4plus", EngineRealESRGAN},
    {"models-realesrgan-x4plus", "realesrgan-x4plus", "ModelRealESRGAN_x4plus", "Real-ESRGAN x4plus - photo / realistic 3D (good)", "RealESRGAN-x4plus", EngineRealESRGAN},
    {"models-bsrgan", "bsrgan", "ModelBSRGAN", "BSRGAN - photo (2x, strong denoise)", "BSRGAN", EngineRealESRGAN},
    {"models-nomos2-otf", "nomos2-otf", "ModelNomos2_otf", "Nomos2 otf - photo (only good in special cases)", "Nomos2-otf", EngineRealESRGAN},
    {"models-nomoswebphoto", "nomoswebphoto", "ModelNomosWebPhoto", "NomosWebPhoto - noisy photo (only good in special cases)", "NomosWebPhoto", EngineRealESRGAN},
    {"models-realesrgan-x4plus-anime", "realesrgan-x4plus-anime", "ModelRealESRGAN_x4plus_anime", "Real-ESRGAN x4plus anime - illustration (strong)", "RealESRGAN-x4plus-anime", EngineRealESRGAN},
    {"models-realesr-animevideov3", "realesr-animevideov3", "ModelRealESR_animevideov3", "Real-ESRGAN animevideo v3 - anime frames (fast)", "RealESR-animevideov3", EngineRealESRGAN},
    {"models-cunet", "cunet", "ModelW2X_CUnet", "waifu2x CUnet - illustration (faithful)", "CUnet", EngineWaifu2x},
    {"models-upresnet10", "upresnet10", "ModelW2X_UpResNet10", "waifu2x UpResNet10 - illustration (balanced)", "UpResNet10", EngineWaifu2x},
    {"models-upconv_7_anime_style_art_rgb", "upconv_7_anime_style_art_rgb", "ModelW2X_UpRGB", "waifu2x UpRGB - illustration (fastest)", "UpRGB", EngineWaifu2x},
    {"models-upconv_7_photo", "upconv_7_photo", "ModelW2X_UpPhoto", "waifu2x UpPhoto - photo (light, fast, balanced)", "UpPhoto", EngineWaifu2x},
};
static const char* const DefaultModelType = "realcugan-se";
static const char* const FallbackModelType = "cunet";

// Non-AI Scale filters (main window "Filter"), in list order. taps: 0 none, 1 Lanczos (2/3/4/8), 2 Jinc (3/4/8)
struct NonAiFilterInfo { const char* cli; const char* title; const char* fileName; int taps; bool rings; const char* tip; };
static const NonAiFilterInfo g_nonAiFilters[] = {
    {"nearest", "Nearest Neighbor", "Nearest", 0, false,
     "Copies the nearest pixel: hard, blocky edges and no blur. Best for pixel art at whole-number scales (2x, 3x, 4x)."},
    {"bilinear", "Bilinear", "Bilinear", 0, false, "Blends the nearest pixels: fast and soft, a little blurry. No halos."},
    {"mitchell", "Bicubic Mitchell", "Mitchell", 0, false,
     "Soft and smooth, with almost no halos around edges. A safe choice for every picture."},
    {"catrom", "Bicubic Catmull-Rom", "CatmullRom", 0, true, "Sharper than Mitchell, with slight halos."},
    {"lanczos", "Lanczos", "Lanczos", 1, true,
     "Sharp and keeps fine detail, with some halos around hard edges. More taps = sharper, with more halos. Anti-Ringing reduces them."},
    {"spline36", "Spline36", "Spline36", 0, true, "Between Catmull-Rom and Lanczos: sharp, with clean edges and few halos."},
    {"jinc", "Jinc", "Jinc", 2, true,
     "Looks at the pixels in a circle around each point: sharp, with smooth diagonal edges and few jagged steps. Best for enlarging. Quite slow; more taps are slower."},
};
static const int NonAiFilterCount = (int)(sizeof(g_nonAiFilters) / sizeof(g_nonAiFilters[0]));
static const int DefaultNonAiFilter = 2; // Bicubic Mitchell

// Post-AI Conversion Settings (Preferences): the resize of the AI result to the exact output size
struct PostFilterInfo { const char* key; const char* title; const char* cli; int taps; bool rings; const char* tip; };
static const PostFilterInfo g_postFilters[] = {
    {"mitchell", "Bicubic Mitchell", "mitchell", 0, false, "Soft and smooth, with almost no halos around edges. A safe choice for every picture."},
    {"catrom", "Bicubic Catmull-Rom", "catrom", 0, true, "Sharper than Mitchell, with slight halos. The filter RePicturer used before v3.0."},
    {"lanczos3", "Lanczos 3-tap", "lanczos", 3, true, "Sharp and keeps fine detail, with some halos around hard edges. Anti-Ringing reduces them."},
    {"lanczos4", "Lanczos 4-tap", "lanczos", 4, true, "The sharpest filter, with the most halos. Best with Anti-Ringing turned on."},
    {"spline36", "Spline36", "spline36", 0, true, "Between Catmull-Rom and Lanczos: sharp, with clean edges and few halos."},
    {"jinc3", "Jinc 3-tap", "jinc", 3, true, "Sharp, but quite slow."},
};
static const int PostFilterCount = (int)(sizeof(g_postFilters) / sizeof(g_postFilters[0]));

static const char* const AntiRingingCli[3] = {"off", "relaxed", "strict"};
static const char* const DebandCli[4] = {"off", "low", "medium", "high"};
static const char* const DitherCli[3] = {"off", "ordered", "error-diffusion"};
// the image types the program reads: fixed, not a setting
static const char* const DefaultInputExtList = "png:jpg:jpeg:tif:tiff:bmp:tga:webp:gif";
// "PNG | JPG | JPEG | ..." for display
static std::string ExtListDisplay()
{
    std::string r;
    for (std::string e : Split(DefaultInputExtList, ':', true))
    {
        for (char& c : e) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        r += (r.empty() ? "" : " | ") + e;
    }
    return r;
}
// explorer settings an earlier version wrote: accepted by the setting.ini check, removed on the next save
static const char* const LegacyBrowserKeys[] = {"LastBrowserBookmarks", "LastBrowserPinned", "LastBrowserView",
    "LastBrowserFoldersFirst", "LastBrowserPreview", "LastBrowserAutoOpen", "LastBrowserColumns", "LastInputFileExt", "LastBrowserHidden", "LastOutputDepth", "LastUseTTA", "LastGpuIds", "LastTileSizes", "LastProcThreads", "LastLoadThreads", "LastSaveThreads", "LastIsArgStartAuto", "LastIsArgStartSuccessFinish", "LastVerboseLog", "LastAutoMode"};

// ---- value rules of setting.ini (CheckSettingFile, SaveIni)

// whole number in [lo, hi], digits with an optional leading '-'
static bool IsIntIn(const std::string& s, long lo, long hi)
{
    if (s.empty() || s.size() > 10) return false;
    size_t i = s[0] == '-' ? 1 : 0;
    if (i == s.size()) return false;
    for (size_t k = i; k < s.size(); k++)
        if (s[k] < '0' || s[k] > '9') return false;
    const long v = strtol(s.c_str(), nullptr, 10);
    return v >= lo && v <= hi;
}

// a typed whole number: digits only, no leading zero ("0" itself is fine), in [lo, hi]
static bool IsIntTextIn(const std::string& s, int lo, int hi)
{
    if (s.empty() || s.size() > 6 || (s.size() > 1 && s[0] == '0')) return false;
    for (const char c : s)
        if (c < '0' || c > '9') return false;
    const int v = atoi(s.c_str());
    return v >= lo && v <= hi;
}

// ---------------------------------------------------------------- model capabilities

bool ModelEntry::NoiseLevelAvailable(int level) const
{
    if (level < 0 || level > 3) return false;
    if (engine == EngineWaifu2x) return noise[level] || noiseScale[level];
    if (engine == EngineRealCUGAN)
    {
        const int variant = level == 0 ? -1 : level; // level 0 = conservative
        for (int s = 2; s <= 4; s++)
            if (cugan[s][variant + 2]) return true;
        return false;
    }
    // Real-ESRGAN: only models with one network per level (realesr-general-x4v3) have denoise levels;
    // models with detail levels (NMKD Siax) have all four
    if (HasDetailLevels()) return true;
    for (int s = 2; s <= 4; s++)
        if (esrNoise[s][level]) return true;
    return false;
}

bool ModelEntry::BuiltInCleanup() const
{
    if (engine != EngineRealESRGAN) return false;
    for (int s = 2; s <= 4; s++)
        for (int l = 0; l < 4; l++)
            if (esrNoise[s][l]) return false;
    return true;
}

bool ModelEntry::AnyDenoise() const
{
    if (engine == EngineRealESRGAN) return CanMagnify(); // the network restores by itself
    for (int l = 0; l < 4; l++)
        if (NoiseLevelAvailable(l)) return true;
    return false;
}

bool ModelEntry::CanMagnify() const
{
    if (engine == EngineWaifu2x) return scale;
    for (int s = 2; s <= 4; s++)
    {
        if (engine == EngineRealCUGAN && cugan[s][0]) return true;
        if (engine == EngineRealESRGAN && esr[s]) return true;
    }
    return false;
}

namespace
{
    std::vector<int> CommonDivisorList(const int N)
    {
        std::vector<int> list;
        const int sq = (int)sqrt((double)N);
        for (int i = 1; i <= sq; i++)
            if (N % i == 0) list.push_back(i);
        const size_t sqs = list.size();
        for (size_t i = 0; i < sqs; i++)
            list.push_back(N / list[i]);
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
        return list;
    }

    // boost relativePath equivalent
    std::string RelativePath(const std::string& path, const std::string& base)
    {
        std::error_code ec;
        fs::path r = fs::relative(U8Path(path), U8Path(base), ec);
        if (ec || r.empty()) return FileName(path);
        return PathU8(r);
    }

    void CopyStr(char* dst, size_t n, const std::string& s)
    {
        snprintf(dst, n, "%s", s.c_str());
    }
}

// ============================================================================ construction

DialogEvent::DialogEvent() : mode(eModeNoiseScale), modeStr("noise_scale"), noise_level(0), scale_ratio(1.0), scale_width(0), scale_height(0),
    process("gpu"), outputExt(".png"), inputFileExt(DefaultInputExtList), output_quality(-1),
    crop_size(0), batch_size(2), gpu_no(-1), isLastError(false), scaleType(eScaleTypeEnd), modelType(0),
    isOutputNoOverwrite(false), useCustomDirs(false), isSetInitCrop(false),
    syncgap(3), vramPercent(60), ramPercent(60), gpuState(0), cancelFlag(false)
{
    // the input types are fixed: ready before anything is dropped, typed or browsed
    for (auto ext : Split(inputFileExt, ':', true))
        extList.push_back("." + ToLowerAscii(ext));
}

DialogEvent::~DialogEvent()
{
    {
        std::lock_guard<std::mutex> g(procLock);
        if (proc) proc->Kill();
    }
    cancelFlag = true;
    if (processThread.joinable()) processThread.join();
    if (gpuThread.joinable()) gpuThread.join();
}

std::string DialogEvent::CliPath() const
{
#ifdef _WIN32
    return JoinPath(exeDir, "repicturer-cli.exe");
#else
    return JoinPath(exeDir, "repicturer-cli");
#endif
}

std::string DialogEvent::SettingPath() const
{
    return JoinPath(exeDir, SettingFileName);
}

void DialogEvent::MessageBox(const std::string& text, const std::string& title, int icon)
{
    msgBoxes.push_back({title, text, icon});
}

void DialogEvent::PostEvent(const Event& e)
{
    std::lock_guard<std::mutex> g(eventLock);
    events.push_back(e);
}

// ============================================================================ models / gpus

void DialogEvent::ScanModels()
{
    models.clear();
    auto has = [](const std::string& dir, const std::string& base) {
        return PathExists(JoinPath(dir, base + ".param")) && PathExists(JoinPath(dir, base + ".bin"));
    };
    auto fill = [&has](ModelEntry& m) {
        for (int n = 0; n < 4; n++)
        {
            std::string s = std::to_string(n);
            m.noise[n] = has(m.dir, "noise" + s + "_model");
            m.noiseScale[n] = has(m.dir, "noise" + s + "_scale2.0x_model");
        }
        m.scale = has(m.dir, "scale2.0x_model");
        for (int sc = 2; sc <= 4; sc++)
        {
            const std::string up = "up" + std::to_string(sc) + "x-";
            m.cugan[sc][0] = has(m.dir, up + "no-denoise");
            m.cugan[sc][1] = has(m.dir, up + "conservative");
            for (int d = 1; d <= 3; d++) m.cugan[sc][d + 2] = has(m.dir, up + "denoise" + std::to_string(d) + "x");
            m.esr[sc] = has(m.dir, "x" + std::to_string(sc));
            for (int d = 0; d < 4; d++) m.esrNoise[sc][d] = has(m.dir, "x" + std::to_string(sc) + "-denoise" + std::to_string(d));
            for (int d = 0; d < 3; d++) m.esrDetail[sc][d] = has(m.dir, "x" + std::to_string(sc) + "-detail" + std::to_string(d));
            if (m.engine == EngineRealESRGAN)
            {
                std::error_code fec;
                const auto bytes = fs::file_size(U8Path(JoinPath(m.dir, "x" + std::to_string(sc) + ".bin")), fec);
                if (!fec && bytes > 20u * 1024 * 1024) m.heavy = true;
            }
        }
    };
    std::set<std::string> known;
    for (const auto& b : g_builtinModels)
    {
        known.insert(b.folder);
        std::string dir = JoinPath(exeDir, b.folder);
        if (!IsDirectory(dir)) continue;
        ModelEntry m;
        m.dir = dir;
        m.folder = b.folder;
        m.type = b.type;
        m.langKey = b.langKey;
        m.name = b.name;
        m.engine = b.engine;
        fill(m);
        models.push_back(m);
    }
    // custom models: any other models-* folder next to the executable (name from model.ini)
    std::error_code ec;
    std::vector<std::string> extra;
    for (auto it = fs::directory_iterator(U8Path(exeDir), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
    {
        if (!it->is_directory(ec)) continue;
        std::string f = PathU8(it->path().filename());
        if (f.rfind("models-", 0) != 0 || known.count(f)) continue;
        extra.push_back(f);
    }
    std::sort(extra.begin(), extra.end());
    for (const auto& f : extra)
    {
        ModelEntry m;
        m.dir = JoinPath(exeDir, f);
        m.folder = f;
        m.type = f.substr(7);
        m.name = f.substr(7);
        std::string ini;
        if (ReadTextFileUtf8(JoinPath(m.dir, "model.ini"), ini))
        {
            for (const auto& line : Split(ini, '\n', true))
            {
                std::string t = Trim(line);
                if (t.rfind("name=", 0) == 0) m.name = Trim(t.substr(5));
                if (t == "engine=realcugan") m.engine = EngineRealCUGAN;
                if (t == "engine=realesrgan") m.engine = EngineRealESRGAN;
            }
        }
        fill(m);
        models.push_back(m);
    }
}

void DialogEvent::StartGpuDetect(bool showResult)
{
    if (gpuState == 1) { gpuShowResult = gpuShowResult || showResult; return; }
    if (gpuThread.joinable()) gpuThread.join();
    gpuShowResult = showResult;
    gpuApplied = false;
    gpuState = 1;
    const std::string exe = CliPath();
    gpuThread = std::thread([this, exe]() {
        std::vector<GpuDevice> found;
        std::string err;
        std::mutex m;
        if (!PathExists(exe))
            err = T("not found:") + " " + exe;
        else
        {
            Subprocess p;
            std::string serr;
            bool ok = p.Start(exe, {"--list-gpu"}, [&](int stream, const std::string& line) {
                std::lock_guard<std::mutex> g(m);
                if (stream == 1 && line.rfind("GPU\t", 0) == 0)
                {
                    auto c = Split(line, '\t', false);
                    if (c.size() >= 5)
                        found.push_back({atoi(c[1].c_str()), c[2], c[3], atoi(c[4].c_str()), c.size() >= 6 ? atoi(c[5].c_str()) : 0});
                }
                else if (stream == 2 && !line.empty())
                    serr += line + "\n";
            }, err);
            if (ok) p.Wait();
            if (found.empty() && err.empty()) err = serr;
        }
        std::lock_guard<std::mutex> g(eventLock);
        gpusPending = found;
        gpuErrorPending = err;
        gpuState = 2;
    });
}

std::vector<std::string> DialogEvent::DeviceComboItems() const
{
    std::vector<std::string> v;
    v.push_back(L2("DeviceAuto", "Auto (GPU, CPU if no GPU)"));
    for (const auto& g : gpus) v.push_back(Format("GPU %d: %s", g.index, g.name.c_str()));
    v.push_back(L2("DeviceCPU", "CPU"));
    return v;
}

int DialogEvent::DeviceComboIndex() const
{
    if (process == "cpu") return (int)gpus.size() + 1;
    if (gpu_no < 0) return 0;
    for (size_t i = 0; i < gpus.size(); i++)
        if (gpus[i].index == gpu_no) return (int)i + 1;
    return 0;
}

void DialogEvent::SetDeviceFromCombo(int idx)
{
    if (idx <= 0) { process = "gpu"; gpu_no = -1; }
    else if (idx > (int)gpus.size()) { process = "cpu"; }
    else { process = "gpu"; gpu_no = gpus[idx - 1].index; }
}

// ============================================================================ caffe logic

std::string DialogEvent::AddName() const
{
    if (mode == eModeNonAI)
    {
        // photo(Lanczos3)(AR-Relaxed)(x2.00).png
        const NonAiFilterInfo& fi = g_nonAiFilters[std::min(NonAiFilterCount - 1, std::max(0, nonAiFilter))];
        std::string addstr = std::string("(") + fi.fileName;
        if (fi.taps == 1) addstr += std::to_string(lanczosTaps);
        if (fi.taps == 2) addstr += std::to_string(jincTaps);
        addstr += ")";
        if (fi.rings && nonAiAR == 1) addstr += "(AR-Relaxed)";
        if (fi.rings && nonAiAR == 2) addstr += "(AR-Strict)";
        if (scaleType == eScaleTypeRatio)
            addstr += "(x" + Format("%.2f", scale_ratio) + ")";
        else if (scaleType == eScaleTypeWidth)
            addstr += "(width " + std::to_string(scale_width) + ")";
        else if (scaleType == eScaleTypeHeight)
            addstr += "(height " + std::to_string(scale_height) + ")";
        else
            addstr += "(" + std::to_string(scale_width) + "x" + std::to_string(scale_height) + ")";
        return addstr;
    }

    std::string addstr("(");
    if (modelType >= 0 && modelType < (int)models.size()) addstr += models[modelType].name;
    addstr += ")";

    addstr += "(";
    switch (mode)
    {
    case eModeNoise: addstr += "noise"; break;
    case eModeScale: addstr += "scale"; break;
    case eModeNoiseScale: addstr += "noise_scale"; break;
    }
    addstr += ")";

    const bool detailLevels = modelType >= 0 && modelType < (int)models.size() && models[modelType].HasDetailLevels();
    if (detailLevels)
        addstr += "(Detail" + std::to_string(noise_level) + ")";
    else if (mode == eModeNoise || mode == eModeNoiseScale)
        addstr += "(Level" + std::to_string(noise_level) + ")";

    if (mode == eModeScale || mode == eModeNoiseScale)
    {
        if (scaleType == eScaleTypeRatio)
            addstr += "(x" + Format("%.2f", scale_ratio) + ")";
        else if (scaleType == eScaleTypeWidth)
            addstr += "(width " + std::to_string(scale_width) + ")";
        else if (scaleType == eScaleTypeHeight)
            addstr += "(height " + std::to_string(scale_height) + ")";
        else
            addstr += "(" + std::to_string(scale_width) + "x" + std::to_string(scale_height) + ")";
    }


    return addstr;
}

bool DialogEvent::SyncMember(const bool NotSyncCropSize, const bool silent)
{
    bool ret = true;
    const std::string& errTitle = L("MessageTitleError");

    if (input_str_multi.empty())
        input_str = editInput;

    output_str = editOutput;

    switch (radioMode)
    {
    case 3: mode = eModeNonAI; modeStr = "non-ai-scale"; break;
    case 2: mode = eModeNoise; modeStr = "noise"; break;
    case 1: mode = eModeScale; modeStr = "scale"; break;
    default: mode = eModeNoiseScale; modeStr = "noise_scale"; break;
    }

    noise_level = std::min(3, std::max(0, radioNoise));
    scaleType = (eScaleType)std::min(3, std::max(0, radioScale));

    {
        double d;
        if (!ParseDouble(editScaleRatio, d) || d <= 0.0)
        {
            if (scaleType == eScaleTypeRatio)
            {
                ret = false;
                if (!silent) MessageBox(L("MessageScaleRateCheckError"), errTitle, IconError);
            }
        }
        else
            scale_ratio = d;
    }

    {
        long l;
        if (!ParseInt(editScaleWidth, l) || l <= 0)
        {
            if (scaleType == eScaleTypeWidth)
            {
                ret = false;
                if (!silent) MessageBox(L("MessageScaleWidthCheckError"), errTitle, IconError);
            }
        }
        else
            scale_width = (int)l;
    }

    {
        long l;
        if (!ParseInt(editScaleHeight, l) || l <= 0)
        {
            if (scaleType == eScaleTypeHeight)
            {
                ret = false;
                if (!silent) MessageBox(L("MessageScaleWidthCheckError"), errTitle, IconError);
            }
        }
        else
            scale_height = (int)l;
    }

    if (scaleType == eScaleTypeWidthHeight)
    {
        // the Width and Height boxes above
        long w, h;
        if (ParseInt(editScaleWidth, w) && w > 0 && ParseInt(editScaleHeight, h) && h > 0)
        {
            scale_width = (int)w;
            scale_height = (int)h;
        }
        else
        {
            ret = false;
            if (!silent) MessageBox(L("MessageScaleWidthCheckError"), errTitle, IconError);
        }
    }

    if (comboModel >= 0 && comboModel < (int)models.size())
    {
        modelType = comboModel;
        model_dir = models[comboModel].dir;
    }

    if (outExtIndex < 0 || outExtIndex >= g_output_format_count)
    {
        if (!silent) MessageBox(L("MessageOutputExtentionCheckError"), errTitle, IconError);
    }
    else
    {
        const OutputFormatInfo& elm = g_output_formats[outExtIndex];
        outputExt = std::string(".") + elm.ext;
        if (elm.has_quality)
        {
            long num;
            if (!ParseInt(editQuality, num) || num < elm.quality_min || num > elm.quality_max)
            {
                output_quality = -1;
                ret = false;
                if (!silent) MessageBox(L("MessageOutputQualityCheckError"), errTitle, IconError);
            }
            else
                output_quality = (int)num;
        }
        else
            output_quality = -1;
    }

    inputFileExt = DefaultInputExtList;
    extList.clear();
    for (auto ext : Split(inputFileExt, ':', true))
        extList.push_back("." + ToLowerAscii(ext));

    if (!NotSyncCropSize)
    {
        long l;
        if (!IsIntTextIn(Trim(comboCrop), 0, MaxSplitSize) || !ParseInt(Trim(comboCrop), l))
        {
            crop_size = 0;
            ret = false;
            if (!silent) MessageBox(SplitSizeRangeText(), errTitle, IconError);
        }
        else // 0 = auto, 1 = no split (the whole image), 2+ = tile size
            crop_size = (int)l;
    }

    {
        long l;
        if (!IsIntTextIn(Trim(comboBatch), 1, MaxBatchSizeList) || !ParseInt(Trim(comboBatch), l))
        {
            batch_size = 2;
            ret = false;
            if (!silent) MessageBox(ThreadsRangeText(), errTitle, IconError);
        }
        else
            batch_size = (int)l;
    }

    return ret;
}

void DialogEvent::SetCropSizeList(const std::string& input_path)
{
    if (isSetInitCrop) return;

    int gcd = 1;
    if (PathExists(input_path) && !IsDirectory(input_path))
    {
        int w, h;
        if (!ProbeImageSize(input_path, w, h)) return;
        gcd = std::gcd(w, h);
    }

    cropItems.clear();

    std::vector<int> list(CommonDivisorList(gcd));
    list.erase(std::remove_if(list.begin(), list.end(), [](const int v) { return v < MinCommonDivisor || v > MaxSplitSize; }), list.end());

    // ncnn picks the tile size from the free gpu memory: "0" is the recommended value
    cropItems.push_back("0");
    cropItems.push_back("1"); // no split: the whole image in one piece

    if (!list.empty())
        cropItems.push_back(CropSeparator);

    for (const int n : list)
        cropItems.push_back(std::to_string(n));

    cropItems.push_back(CropSeparator);
    for (const int n : CropSizeList)
        if (n <= MaxSplitSize) cropItems.push_back(std::to_string(n));

    if (strlen(comboCrop) == 0)
        CopyStr(comboCrop, sizeof(comboCrop), cropItems[0]);
}

void DialogEvent::ReplaceAddString()
{
    SyncMember(true, true);

    const std::string output_path = output_str;
    std::string stem;
    const bool isFile = input_str_multi.empty() && !IsDirectory(input_str);

    if (isFile) stem = Stem(output_path);
    else stem = FileName(output_path);

    if (!stem.empty() && stem.length() >= autoSetAddName.length())
    {
        const auto pos = stem.rfind(autoSetAddName);
        if (pos != std::string::npos && !autoSetAddName.empty())
        {
            const std::string addstr(AddName());
            std::string new_name = stem;
            new_name.replace(pos, autoSetAddName.length(), addstr);
            autoSetAddName = addstr;

            std::string new_out_path;
            if (isFile) new_out_path = JoinPath(ParentPath(output_path), new_name + outputExt);
            else new_out_path = JoinPath(ParentPath(output_path), new_name);

            CopyStr(editOutput, sizeof(editOutput), NativeSeparators(new_out_path));
            output_str = editOutput;
        }
    }
}

void DialogEvent::AddLogMessage(const std::string& msg)
{
    if (logMessage.empty()) logMessage += msg;
    else logMessage += "\n" + msg;
}

static std::string FormatDuration(const char* fmt, std::chrono::steady_clock::duration d)
{
    long long t = std::chrono::duration_cast<std::chrono::milliseconds>(d).count();
    if (t < 0) t = 0;
    const int msec = (int)(t % 1000); t /= 1000;
    const int sec = (int)(t % 60); t /= 60;
    const int min = (int)(t % 60); t /= 60;
    const int hour = (int)t;
    return Format(fmt, hour, min, sec, msec);
}

void DialogEvent::Waifu2xTime()
{
    std::string p;
    if (usedDevices.empty()) p = process == "cpu" ? "CPU" : "GPU (Vulkan)";
    else
        for (size_t i = 0; i < usedDevices.size(); i++) p += (i ? ", " : "") + TranslateDetail(usedDevices[i]);
    std::string msg = Format(L("MessageUseProcessorMode").c_str(), p.c_str());
    const auto initEnd = readyReceived ? readyTime : startTime;
    msg += "\n" + FormatDuration(L("MessageProcessTime").c_str(), endTime - initEnd);
    msg += "\n" + FormatDuration(L("MessageInitTime").c_str(), initEnd - startTime);
    AddLogMessage(msg);
}

void DialogEvent::SaveIni(const bool isSyncMember)
{
    if (isSyncMember) SyncMember(true, true);

    IniFile ini;
    ini.Load(SettingPath());
    const char* S = "Setting";

    std::string tScaleMode;
    if (scaleType == eScaleTypeRatio) tScaleMode = "Ratio";
    else if (scaleType == eScaleTypeWidth) tScaleMode = "Width";
    else if (scaleType == eScaleTypeHeight) tScaleMode = "Height";
    else tScaleMode = "WidthHeight";

    // only values the startup check (CheckSettingFile) accepts are written: a half typed value in the window is
    // stored as its default, so setting.ini never looks broken because of the program's own save
    const OutputFormatInfo* fmt = find_output_format(outputExt.c_str());
    std::string tQuality;
    if (fmt && fmt->has_quality)
        tQuality = std::to_string(output_quality >= fmt->quality_min && output_quality <= fmt->quality_max ? output_quality : fmt->quality_default);
    const std::string tCropText = Trim(comboCrop);
    long tCropNum;
    const std::string tCrop = ParseInt(tCropText, tCropNum) && (tCropNum >= 0 && tCropNum <= MaxSplitSize) ? tCropText : "0";

    ini.Set(S, "LastScaleMode", tScaleMode);
    ini.Set(S, "LastScale", scale_ratio > 0.0 ? Format("%.2f", scale_ratio) : "1.00");
    ini.Set(S, "LastScaleWidth", scale_width > 0 && scale_width <= 999999999 ? std::to_string(scale_width) : "");
    ini.Set(S, "LastScaleHeight", scale_height > 0 && scale_height <= 999999999 ? std::to_string(scale_height) : "");
    ini.Set(S, "LastScaleWidthHeight", scale_width > 0 && scale_height > 0 && scale_width <= 999999999 && scale_height <= 999999999 ? std::to_string(scale_width) + "x" + std::to_string(scale_height) : "");
    ini.Set(S, "LastOutputExt", fmt ? std::string(".") + fmt->ext : std::string(".png"));
    ini.Set(S, "LastMode", modeStr);
    ini.Set(S, "LastNoiseLevel", std::to_string(noise_level));
    ini.Set(S, "LastProcess", process);
    ini.Set(S, "LastModelType", modelType >= 0 && modelType < (int)models.size() ? models[modelType].type : DefaultModelType);
    ini.Set(S, "LastDeviceNo", std::to_string(gpu_no >= -1 && gpu_no <= 63 ? gpu_no : -1));
    ini.Set(S, "LastOutputQuality", tQuality);
    ini.Set(S, "LastLanguage", LangName);
    ini.Set(S, "LastIsOutputNoOverwrite", isOutputNoOverwrite ? "1" : "0");
    ini.Set(S, "LastInputDirFix", tInputDirFix);
    ini.Set(S, "LastOutputDirFix", tOutputDirFix);
    ini.Set(S, "LastUseCustomDirs", useCustomDirs ? "1" : "0");
    ini.Set(S, "LastBatchSize", std::to_string(batch_size >= 1 && batch_size <= 1024 ? batch_size : 2));
    ini.Set(S, "LastCropSize", tCrop);
    ini.Set(S, "LastSyncGap", std::to_string(syncgap));
    ini.Set(S, "LastVramPercent", std::to_string(vramPercent));
    ini.Set(S, "LastRamPercent", std::to_string(ramPercent));
    ini.Set(S, "LastNonAIFilter", g_nonAiFilters[std::min(NonAiFilterCount - 1, std::max(0, nonAiFilter))].cli);
    ini.Set(S, "LastLanczosTaps", std::to_string(lanczosTaps));
    ini.Set(S, "LastJincTaps", std::to_string(jincTaps));
    ini.Set(S, "LastNonAIAntiRinging", AntiRingingCli[std::min(2, std::max(0, nonAiAR))]);
    ini.Set(S, "LastNonAILinearLight", nonAiLinear ? "1" : "0");
    ini.Set(S, "LastPostFilter", g_postFilters[std::min(PostFilterCount - 1, std::max(0, postFilter))].key);
    ini.Set(S, "LastPostAntiRinging", AntiRingingCli[std::min(2, std::max(0, postAR))]);
    ini.Set(S, "LastPostLinearLight", postLinear ? "1" : "0");
    ini.Set(S, "LastPreDeband", DebandCli[std::min(3, std::max(0, preDeband))]);
    ini.Set(S, "LastPostDither", DitherCli[std::min(2, std::max(0, postDither))]);
    ini.Set(S, "LastNonAIDeband", DebandCli[std::min(3, std::max(0, nonAiDeband))]);
    ini.Set(S, "LastNonAIDither", DitherCli[std::min(2, std::max(0, nonAiDither))]);
    {
        const FileBrowser::Prefs& bp = fileBrowser.prefs;
        ini.Set(S, "LastBrowserSort", std::to_string(bp.sortColumn));
        ini.Set(S, "LastBrowserSortDesc", bp.sortDescending ? "1" : "0");
        // written by an earlier version (explorer features since removed): dropped from the file
        for (const char* old : LegacyBrowserKeys) ini.Remove(S, old);
        ini.Set(S, "LastBrowserFolderIn", lastBrowseIn);
        ini.Set(S, "LastBrowserFolderOut", lastBrowseOut);
    }
    if (!ini.Save(SettingPath()))
    {
        // read-only install folder (e.g. /opt on linux): nothing else to do, settings are just not kept
    }
}

void DialogEvent::SetWindowTextLang()
{
    // labels are looked up every frame; only the dependent texts need a refresh
    SetQuality(false);
}

void DialogEvent::SetQuality(const bool SetDefaultQuality)
{
    if (outExtIndex < 0 || outExtIndex >= g_output_format_count) return;
    const OutputFormatInfo& elm = g_output_formats[outExtIndex];

    if (!elm.has_quality)
    {
        qualityEnabled = false;
        editQuality[0] = 0;
        qualityTitle = L("IDC_STATIC_OUTPUT_QUALITY");
        output_quality = -1;
    }
    else
    {
        qualityEnabled = true;
        if (SetDefaultQuality)
            CopyStr(editQuality, sizeof(editQuality), std::to_string(elm.quality_default));
        qualityTitle = L("IDC_STATIC_OUTPUT_QUALITY") + " (" + std::to_string(elm.quality_min) + "-" + std::to_string(elm.quality_max) + ")"; // e.g. (0-100), (1-101), (0-1)
    }
}

// ============================================================================ processing

void DialogEvent::ProcessWaifu2x(Job job)
{
    std::vector<std::pair<std::string, std::string>> file_paths;
    bool failed = false;

    auto failDir = [&](const std::string& dir) {
        Event e;
        e.type = EvFailCreateDir;
        e.a = dir;
        PostEvent(e);
        failed = true;
    };

    auto collect = [&](const std::string& input_path, const std::string& output_base, bool multi) {
        std::vector<std::pair<std::string, std::string>> list;
        std::error_code ec;
        // an output folder inside the input folder must not be read back as input (second run)
        const std::string outKey = ToLowerAscii(PathU8(U8Path(AbsolutePath(output_base)).lexically_normal()));
        fs::recursive_directory_iterator it(U8Path(input_path), fs::directory_options::skip_permission_denied, ec);
        for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        {
            std::error_code ec2;
            if (it->is_directory(ec2))
            {
                const std::string d = ToLowerAscii(PathU8(it->path().lexically_normal()));
                if (d == outKey || (d.size() > outKey.size() && d.compare(0, outKey.size(), outKey) == 0 && (d[outKey.size()] == '/' || d[outKey.size()] == '\\')))
                    it.disable_recursion_pending();
                // the output folder itself (multi mode: output_base/<input name>) is skipped as well
                continue;
            }
            const std::string p = PathU8(it->path());
            const std::string ext = ToLowerAscii(Extension(p));
            if (std::find(job.extList.begin(), job.extList.end(), ext) == job.extList.end()) continue;
            const std::string out_relative = RelativePath(p, input_path);
            std::string out_absolute = multi ? JoinPath(JoinPath(output_base, FileName(input_path)), out_relative) : JoinPath(output_base, out_relative);
            const std::string out = JoinPath(ParentPath(out_absolute), Stem(out_absolute)) + job.outputExt;
            list.emplace_back(p, out);
        }
        std::sort(list.begin(), list.end());
        return list;
    };

    const auto inputFunc = [&](const std::string& input) {
        const std::string input_path = AbsolutePath(input);
        if (IsDirectory(input_path))
        {
            const std::string output_path = AbsolutePath(job.outputStr);
            if (!PathExists(output_path) && !CreateDirs(output_path)) { failDir(output_path); return; }
            auto list = collect(input_path, output_path, false);
            file_paths.insert(file_paths.end(), list.begin(), list.end());
            for (const auto& p : file_paths)
            {
                const std::string out_dir = ParentPath(p.second);
                if (!PathExists(out_dir) && !CreateDirs(out_dir)) { failDir(out_dir); return; }
            }
        }
        else
        {
            const std::string outDir = ParentPath(job.outputStr);
            if (!outDir.empty() && !PathExists(outDir) && !CreateDirs(outDir)) { failDir(outDir); return; }
            file_paths.emplace_back(input, job.outputStr);
        }
    };

    const auto inputFuncMulti = [&](const std::string& input) {
        const std::string input_path = AbsolutePath(input);
        const std::string output_path = AbsolutePath(job.outputStr);
        if (IsDirectory(input_path))
        {
            if (!PathExists(output_path) && !CreateDirs(output_path)) { failDir(output_path); return; }
            auto list = collect(input_path, output_path, true);
            for (const auto& p : list)
            {
                const std::string out_dir = ParentPath(p.second);
                if (!PathExists(out_dir) && !CreateDirs(out_dir)) { failDir(out_dir); return; }
            }
            file_paths.insert(file_paths.end(), list.begin(), list.end());
        }
        else
        {
            if (!PathExists(output_path) && !CreateDirs(output_path)) { failDir(output_path); return; }
            file_paths.emplace_back(input_path, JoinPath(output_path, Stem(input_path) + job.outputExt));
        }
    };

    if (job.inputMulti.empty())
        inputFunc(job.inputStr);
    else
        for (const auto& path : job.inputMulti)
        {
            inputFuncMulti(path);
            if (failed) break;
        }

    if (failed || cancelFlag)
    {
        Event e;
        e.type = EvEnd;
        e.n = failed ? -2 : -1000;
        PostEvent(e);
        return;
    }

    // nothing to convert (empty folder / no file with the listed extensions): say so instead of "success"
    if (file_paths.empty())
    {
        Event e;
        e.type = EvFatal;
        e.a = Format(L2("MessageNoInputFiles", "No image files found (input file extensions: %s)").c_str(), Trim(editExtList).c_str());
        PostEvent(e);
        Event end;
        end.type = EvEnd;
        end.n = -2;
        PostEvent(end);
        return;
    }

    // two inputs mapping to the same output (photo.jpg + photo.png, or same names from different selected
    // folders) would overwrite each other: later ones get the source extension added, e.g. photo_jpg.png
    {
        std::set<std::string> used;
        auto key = [](const std::string& s) { return ToLowerAscii(PathU8(U8Path(s).lexically_normal())); };
        for (auto& p : file_paths)
        {
            if (used.insert(key(p.second)).second) continue;
            const std::string dir = ParentPath(p.second), stem = Stem(p.second), ext = Extension(p.second);
            std::string srcExt = ToLowerAscii(Extension(p.first));
            if (!srcExt.empty() && srcExt[0] == '.') srcExt.erase(0, 1);
            std::string cand = JoinPath(dir, stem + "_" + srcExt + ext);
            for (int n = 2; !used.insert(key(cand)).second; n++)
                cand = JoinPath(dir, stem + "_" + srcExt + "_" + std::to_string(n) + ext);
            Event e;
            e.type = EvLog;
            e.n = 0;
            e.a = Format(L2("MessageNameClash", "%s: same output name as another file, saved as %s").c_str(), FileName(p.first).c_str(), FileName(cand).c_str());
            PostEvent(e);
            p.second = cand;
        }
    }

    // hand the exact file list to the converter (keeps caffe's naming rules for every file)
    std::string list;
    for (const auto& p : file_paths) list += p.first + "\t" + p.second + "\n";
    if (!WriteTextFileUtf8(job.listPath, list))
    {
        Event e;
        e.type = EvFatal;
        e.a = T("cannot write") + " " + job.listPath;
        PostEvent(e);
        Event end;
        end.type = EvEnd;
        end.n = -2;
        PostEvent(end);
        return;
    }

    std::vector<std::string> args = job.args;
    args.insert(args.begin(), {"--file_list", job.listPath, "--progress"});

    {
        Event e;
        e.type = EvLog;
        e.a = Subprocess::QuoteForDisplay(job.exe, args);
        e.n = 1; // verbose only
        PostEvent(e);
    }

    int code = -2;
    {
        std::unique_ptr<Subprocess> p(new Subprocess());
        std::string err;
        bool started;
        {
            std::lock_guard<std::mutex> g(procLock);
            started = !cancelFlag && p->Start(job.exe, args, [this](int stream, const std::string& line) {
                Event e;
                if (stream == 1)
                {
                    auto c = Split(line, '\t', false);
                    if (c[0] == "TOTAL" && c.size() >= 2) { e.type = EvTotal; e.n = atoi(c[1].c_str()); }
                    else if (c[0] == "READY") { e.type = EvReady; }
                    else if (c[0] == "DEVICE" && c.size() >= 3) { e.type = EvDevice; e.a = c[2]; }
                    else if (c[0] == "PROGRESS" && c.size() >= 3) { e.type = EvProgress; e.n = atoi(c[1].c_str()); e.m = atoi(c[2].c_str()); }
                    else if (c[0] == "FAIL" && c.size() >= 5) { e.type = EvFail; e.a = c[1]; e.b = c[2]; e.c = c[3] + "\t" + (c.size() >= 5 ? c[4] : ""); }
                    else if (c[0] == "SKIP" && c.size() >= 3) { e.type = EvSkip; e.a = c[1]; e.b = c[2]; }
                    else if (c[0] == "PLAN" && c.size() >= 3) { e.type = EvPlan; e.a = c[1]; e.b = c[2]; }
                    else if (c[0] == "ANIM" && c.size() >= 4) { e.type = EvAnim; e.a = c[1]; e.b = c[2]; e.c = c[3]; }
                    else if (c[0] == "FRAME" && c.size() >= 4) { e.type = EvFrame; e.a = c[1]; e.n = atoi(c[2].c_str()); e.m = atoi(c[3].c_str()); }
                    else if ((c[0] == "RAM" && c.size() >= 5) || (c[0] == "VRAM" && c.size() >= 6) || (c[0] == "TILEFIT" && c.size() >= 4) || (c[0] == "RETRY" && c.size() >= 4) || (c[0] == "STOP" && c.size() >= 2))
                    {
                        // gpu memory: the limit, a split size lowered to fit, a retry, the conversion stopped
                        e.type = EvMemory;
                        e.a = line;
                    }
                    else { e.type = EvLog; e.a = line; e.n = 1; }
                }
                else
                {
                    e.type = EvLog;
                    e.a = line;
                    e.n = 2;
                }
                PostEvent(e);
            }, err);
            if (started) proc = std::move(p);
        }
        if (started)
        {
            code = proc->Wait();
            std::lock_guard<std::mutex> g(procLock);
            proc.reset();
        }
        else if (!cancelFlag)
        {
            Event e;
            e.type = EvFatal;
            e.a = TranslateDetail(err); // could not start the converter
            PostEvent(e);
        }
    }

    std::error_code ec;
    fs::remove(U8Path(job.listPath), ec);

    Event e;
    e.type = EvEnd;
    e.n = cancelFlag ? -1000 : code;
    PostEvent(e);
}

void DialogEvent::HandleEvents()
{
    std::deque<Event> evs;
    {
        std::lock_guard<std::mutex> g(eventLock);
        evs.swap(events);
    }
    for (const auto& e : evs)
    {
        switch (e.type)
        {
        case EvTotal:
            progressMax = e.n;
            break;
        case EvReady:
            readyReceived = true;
            readyTime = std::chrono::steady_clock::now();
            break;
        case EvDevice:
            usedDevices.push_back(e.a);
            break;
        case EvProgress:
            progressNow = e.n;
            progressMax = e.m;
            frameNow = frameTotal = 0;
            if (e.n == 1) firstDoneTime = std::chrono::steady_clock::now();
            break;
        case EvFail:
            failCount++;
        {
            // e.a kind, e.b input, e.c "output\tdetail"
            const auto tab = e.c.find('\t');
            const std::string out = e.c.substr(0, tab);
            const std::string detail = tab == std::string::npos ? "" : e.c.substr(tab + 1);
            std::string msg;
            if (e.a == "open" || e.a == "decode")
                msg = Format(L("MessageFailedOpenInputFileError").c_str(), e.b.c_str());
            else if (e.a == "write" || e.a == "encode")
                msg = Format(L("MessageFailedOpenOutputFileError").c_str(), out.c_str());
            else
                msg = L("MessageFailedProcessCaffeError") + ": " + e.b;
            if (!detail.empty()) msg += " (" + TranslateDetail(detail) + ")";
            AddLogMessage(msg);
            isLastError = true;
            break;
        }
        case EvAnim:
            AddLogMessage(Format(L2("MessageAnimated", "%s: animated (%s) -> %s").c_str(), FileName(e.a).c_str(), TranslateDetail(e.c).c_str(), e.b.c_str()));
            break;
        case EvFrame:
            frameNow = e.n;
            frameTotal = e.m;
            break;
        case EvMemory:
        {
            const auto c = Split(e.a, '\t', false);
            if (c[0] == "RAM")
                AddLogMessage(Format(T("RAM: %s MB total, %s MB free, memory limit %s %% = %s MB").c_str(), c[1].c_str(), c[2].c_str(), c[3].c_str(), c[4].c_str()));
            else if (c[0] == "VRAM")
                AddLogMessage(Format(T("GPU %s: %s MB VRAM, %s MB free, memory limit %s %% = %s MB").c_str(), c[1].c_str(), c[2].c_str(), c[3].c_str(), c[4].c_str(), c[5].c_str()));
            else if (c[0] == "TILEFIT")
                AddLogMessage(Format(T("Split size %s needs more GPU memory than the limit allows: %s is used instead").c_str(), c[2].c_str(), c[3].c_str()));
            else if (c[0] == "RETRY")
                AddLogMessage(Format(T("%s: GPU error, retry %s of 2 with 1 thread and Split size %s").c_str(), FileName(c[1]).c_str(), c[2].c_str(), c[3].c_str()));
            else
            {
                AddLogMessage(Format(T("%s still failed after 2 retries. The conversion was stopped: lower the Split size or Thread(s), or raise the GPU memory limit in Preferences.").c_str(), FileName(c[1]).c_str()));
                isLastError = true;
            }
            break;
        }
        case EvPlan:
            // the networks that really ran: shown for the first image, for every image with the verbose log
            if (true) // every file is listed
                AddLogMessage(Format(L2("MessagePlan", "%s: %s").c_str(), FileName(e.a).c_str(), TranslatePlan(e.b).c_str()));
            planShown++;
            break;
        case EvSkip:
            skipCount++;
            AddLogMessage(Format(L("MessageNoOverwrite").c_str(), e.b.c_str()));
            break;
        case EvLog:
            if (e.n == 2)
            {
                stderrTail.push_back(e.a);
                if (stderrTail.size() > 30) stderrTail.erase(stderrTail.begin());
            }
            if (e.n == 0 && !e.a.empty()) AddLogMessage(e.a); // n 0 = always shown (the converter's own output stays out of the log)
            break;
        case EvFailCreateDir:
            MessageBox(Format(L("MessageCreateOutDirError").c_str(), e.a.c_str()), L("MessageTitleError"), IconError);
            isLastError = true;
            break;
        case EvFatal:
            AddLogMessage(e.a);
            isLastError = true;
            break;
        case EvEnd:
            endTime = std::chrono::steady_clock::now();
            if (e.n == -1000)
                AddLogMessage(L("MessageCancelError"));
            else if (e.n != 0 && e.n != 1 && e.n != -2)
            {
                // the converter refused to run (bad option, no model, no device ...): show what it said
                isLastError = true;
                for (const auto& l : stderrTail)
                    AddLogMessage(TranslateDetail(l));
            }
            else if (e.n == 1)
                isLastError = true;
            else if (e.n == -2)
                isLastError = true;
            WaitThreadExit();
            break;
        }
    }

    if (gpuState == 2 && !gpuApplied)
    {
        std::lock_guard<std::mutex> g(eventLock);
        gpus = gpusPending;
        gpuError = gpuErrorPending;
        gpuApplied = true;
    }
    if (gpuState == 2 && gpuApplied && gpuShowResult)
    {
        gpuShowResult = false;
        if (gpus.empty())
            MessageBox(L2("MessageGpuNone", "No Vulkan capable GPU was found.\nConversion will fall back to the CPU (slow).\nInstall or update the GPU driver to use the GPU.") +
                (gpuError.empty() ? "" : "\n\n" + TranslateDetail(gpuError)), L("MessageTitleResult"), IconWarning);
        else
        {
            std::string list;
            for (const auto& g : gpus)
            {
                const std::string mem = g.totalMB > 0 ? Format(T("%d MB VRAM, %d MB free").c_str(), g.totalMB, g.heapMB) : Format("%d MB", g.heapMB);
                list += Format("GPU %d: %s (%s, %s)\n", g.index, g.name.c_str(), T(g.type.c_str()).c_str(), mem.c_str());
            }
            MessageBox(Format(L2("MessageGpuFound", "Vulkan can be used\n\n%s").c_str(), list.c_str()), L("MessageTitleResult"), IconInfo);
        }
    }
}

void DialogEvent::Exec()
{
    if (processThread.joinable()) return;
    if (!SyncMember(false)) return;

    const std::string& errTitle = L("MessageTitleError");
    if (input_str.empty() && input_str_multi.empty())
    {
        MessageBox(L("MessageInputPathCheckError"), errTitle, IconError);
        return;
    }
    if (output_str.empty())
    {
        MessageBox(L("MessageOutputPathCheckError"), errTitle, IconError);
        return;
    }
    if (outputExt.empty())
    {
        MessageBox(L("MessageOutputExtCheckError"), errTitle, IconError);
        return;
    }
    {
        const std::vector<std::string> in = input_str_multi.empty() ? std::vector<std::string>{input_str} : input_str_multi;
        std::string err = CheckInputPaths(in);
        const bool single = input_str_multi.empty() && !IsDirectory(input_str);
        if (err.empty()) err = CheckOutputPath(output_str, single, single ? input_str : std::string());
        if (!err.empty())
        {
            MessageBox(err, errTitle, IconError);
            return;
        }
    }
    if (!PathExists(CliPath()))
    {
        MessageBox(Format(L2("MessageExeNotFound", "repicturer-cli was not found:\n%s").c_str(), CliPath().c_str()), errTitle, IconError);
        return;
    }
    const bool nonAI = mode == eModeNonAI;
    if (!nonAI && (modelType < 0 || modelType >= (int)models.size()))
    {
        MessageBox(L("MessageFailedOpenModelFileError"), errTitle, IconError);
        return;
    }
    if (!nonAI)
    {
        // the model must have the networks the selected mode needs
        const ModelEntry& m = models[modelType];
        const bool needNoise = mode != eModeScale;
        const bool needScale = mode != eModeNoise;
        bool ok = true;
        if (m.engine == EngineRealESRGAN)
            ok = m.CanMagnify(); // denoise level is not used by Real-ESRGAN
        else
        {
            if (needNoise && !m.NoiseLevelAvailable(noise_level)) ok = false;
            if (needScale && !m.CanMagnify() && !(needNoise && m.engine == EngineWaifu2x && m.noiseScale[noise_level])) ok = false;
        }
        if (!ok)
        {
            MessageBox(Format(L2("MessageModelModeCheckError", "The selected model cannot be used with this conversion mode / denoise level (%s).").c_str(), m.folder.c_str()), errTitle, IconError);
            return;
        }
    }

    SaveIni(true);

    Job job;
    job.exe = CliPath();
    job.inputStr = input_str;
    job.inputMulti = input_str_multi;
    job.outputStr = output_str;
    job.outputExt = outputExt;
    job.extList = extList;
    static int counter = 0;
#ifdef _WIN32
    const unsigned long pid = (unsigned long)GetCurrentProcessId();
#else
    const unsigned long pid = (unsigned long)getpid();
#endif
    job.listPath = JoinPath(GetTempDir(), Format("repicturer-%lu-%d.txt", pid, ++counter));

    std::vector<std::string>& a = job.args;
    a.push_back("-M"); a.push_back(CliModeName());
    if (!nonAI) { a.push_back("-n"); a.push_back(std::to_string(noise_level)); }
    if (mode != eModeNoise)
    {
        switch (scaleType)
        {
        case eScaleTypeRatio: a.push_back("-s"); a.push_back(Format("%.17g", scale_ratio)); break;
        case eScaleTypeWidth: a.push_back("-W"); a.push_back(std::to_string(scale_width)); break;
        case eScaleTypeHeight: a.push_back("-H"); a.push_back(std::to_string(scale_height)); break;
        default:
            a.push_back("-W"); a.push_back(std::to_string(scale_width));
            a.push_back("-H"); a.push_back(std::to_string(scale_height));
            break;
        }
    }
    if (nonAI)
    {
        // Non-AI Scale: the filter of the main window, linear light from Non-AI Filters Settings
        const NonAiFilterInfo& fi = g_nonAiFilters[std::min(NonAiFilterCount - 1, std::max(0, nonAiFilter))];
        a.push_back("-F"); a.push_back(fi.cli);
        if (fi.taps) { a.push_back("-T"); a.push_back(std::to_string(fi.taps == 1 ? lanczosTaps : jincTaps)); }
        a.push_back("-a"); a.push_back(AntiRingingCli[fi.rings ? std::min(2, std::max(0, nonAiAR)) : 0]);
        if (nonAiLinear) a.push_back("--linear-light");
        a.push_back("--deband"); a.push_back(DebandCli[std::min(3, std::max(0, nonAiDeband))]);
        a.push_back("--dither"); a.push_back(DitherCli[std::min(2, std::max(0, nonAiDither))]);
    }
    else
    {
        a.push_back("-m"); a.push_back(model_dir);
        if (models[modelType].engine == EngineRealCUGAN) { a.push_back("-c"); a.push_back(std::to_string(syncgap)); }
        // Post-AI Conversion Settings: the resize of the AI result to the exact output size
        const PostFilterInfo& pf = g_postFilters[std::min(PostFilterCount - 1, std::max(0, postFilter))];
        a.push_back("-F"); a.push_back(pf.cli);
        if (pf.taps) { a.push_back("-T"); a.push_back(std::to_string(pf.taps)); }
        a.push_back("-a"); a.push_back(AntiRingingCli[pf.rings ? std::min(2, std::max(0, postAR)) : 0]);
        if (postLinear) a.push_back("--linear-light");
        a.push_back("--deband"); a.push_back(DebandCli[std::min(3, std::max(0, preDeband))]);   // before the AI
        a.push_back("--dither"); a.push_back(DitherCli[std::min(2, std::max(0, postDither))]);  // the final resize
    }
    a.push_back("--vram-percent"); a.push_back(std::to_string(vramPercent));
    a.push_back("--ram-percent"); a.push_back(std::to_string(ramPercent));

    std::string gpuArg;
    if (process == "cpu") gpuArg = "-1";
    else if (gpu_no >= 0) gpuArg = std::to_string(gpu_no);
    const std::string tileArg = std::to_string(crop_size);
    const std::string procArg = std::to_string(!nonAI && models[modelType].heavy ? 1 : batch_size); // heavy models: one image at a time
    if (!gpuArg.empty()) { a.push_back("-g"); a.push_back(gpuArg); }
    if (!nonAI) { a.push_back("-t"); a.push_back(tileArg); } // the filters need no split size
    a.push_back("-j"); a.push_back(std::to_string(loadThreads) + ":" + procArg + ":" + std::to_string(saveThreads));
    if (output_quality >= 0) { a.push_back("-q"); a.push_back(std::to_string(output_quality)); }
    if (isOutputNoOverwrite) a.push_back("-k");

    progressNow = 0;
    progressMax = 0;
    cancelFlag = false;
    isLastError = false;
    readyReceived = false;
    usedDevices.clear();
    planShown = 0;
    failCount = skipCount = 0;
    frameNow = frameTotal = 0;
    stderrTail.clear();
    logMessage.clear();
    startTime = std::chrono::steady_clock::now();
    firstDoneTime = startTime;

    processThread = std::thread(&DialogEvent::ProcessWaifu2x, this, job);
}

void DialogEvent::WaitThreadExit()
{
    if (processThread.joinable()) processThread.join();

    if (!isLastError)
    {
        if (!cancelFlag)
        {
            AddLogMessage(Format(L2("MessageSummary", "%d of %d files converted (%d failed, %d skipped)").c_str(),
                std::max(0, progressNow - failCount - skipCount), progressMax, failCount, skipCount));
            AddLogMessage(L("MessageTransSuccess"));
        }
        Waifu2xTime();
#ifdef _WIN32
        MessageBeep(MB_ICONASTERISK);
#endif
    }
    else
    {
        Waifu2xTime();
        MessageBox(L("MessageErrorHappen"), L("MessageTitleError"), IconError);
    }

    if (closeAfterProcess) closeRequested = true;
}

void DialogEvent::Cancel()
{
    cancelFlag = true;
    std::lock_guard<std::mutex> g(procLock);
    if (proc) proc->Kill();
}

void DialogEvent::RequestClose()
{
    SaveIni();
    if (!processThread.joinable())
        closeRequested = true;
    else
    {
#ifdef _WIN32
        MessageBeep(MB_ICONEXCLAMATION);
#endif
    }
}

std::string DialogEvent::CliModeName() const
{
    switch (mode)
    {
    case eModeNoise: return "denoise";
    case eModeScale: return "scale";
    case eModeNonAI: return "non-ai-scale";
    default: return "denoise-scale";
    }
}

void DialogEvent::OnModeChange()
{
    // enable states are derived from radioMode while drawing; this only refreshes the file name
    ReplaceAddString();
}

void DialogEvent::ScaleRadio()
{
    ReplaceAddString();
}

void DialogEvent::CheckGPU()
{
    StartGpuDetect(true);
}

void DialogEvent::OnModelChange()
{
    FixModeForModel();
    OnSetInputFilePath();
    ReplaceAddString();
}

void DialogEvent::OnSetInputFilePath(const std::string& tPath)
{
    if (!PathExists(tPath))
    {
        MessageBox(L("MessageInputCheckError"), L("MessageTitleError"), IconError);
        return;
    }

    input_str_multi.clear();
    SyncMember(true, true);

    std::string outpath = output_dir;

    if (IsDirectory(tPath))
    {
        if (output_dir.empty()) outpath = ParentPath(tPath);
        const std::string addstr(AddName());
        autoSetAddName = addstr;
        std::string dirname = FileName(tPath);
        if (dirname.empty()) dirname = Stem(tPath);
        CopyStr(editOutput, sizeof(editOutput), NativeSeparators(JoinPath(outpath, dirname + addstr)));
        CopyStr(editInput, sizeof(editInput), NativeSeparators(tPath));
    }
    else
    {
        if (output_dir.empty()) outpath = ParentPath(tPath);
        std::string outputFileName = FileName(tPath);
        const auto tailDot = outputFileName.find_last_of('.');
        if (tailDot != std::string::npos) outputFileName.erase(tailDot);
        const std::string addstr(AddName());
        autoSetAddName = addstr;
        CopyStr(editOutput, sizeof(editOutput), NativeSeparators(JoinPath(outpath, outputFileName + addstr + outputExt)));
        CopyStr(editInput, sizeof(editInput), NativeSeparators(tPath));
    }
    input_str = editInput;
    output_str = editOutput;

    SetCropSizeList(tPath);
}

void DialogEvent::OnSetInputFilePath()
{
    SyncMember(true, true);

    if (!input_str_multi.empty())
    {
        CopyStr(editInput, sizeof(editInput), T(MultiFileStr));

        const std::string addstr(AddName());
        autoSetAddName = addstr;

        std::string outpath = output_dir;
        if (output_dir.empty()) outpath = ParentPath(input_str_multi[0]);

        const std::string baseDir = input_str_multi[0];
        std::string filename = IsDirectory(baseDir) ? FileName(baseDir) : Stem(baseDir);
        CopyStr(editOutput, sizeof(editOutput), NativeSeparators(JoinPath(outpath, filename + " multi" + addstr)));
        output_str = editOutput;
    }

    SetCropSizeList("");
}

void DialogEvent::OnSetOutputFilePath(const std::string& tPath)
{
    SyncMember(true, true);

    if (!input_str.empty() || !input_str_multi.empty())
    {
        std::string path = input_str;
        if (!input_str_multi.empty()) path = input_str_multi[0];

        if (IsDirectory(path))
        {
            const std::string addstr(AddName());
            autoSetAddName = addstr;
            output_str = JoinPath(tPath, Stem(path) + addstr);
        }
        else
        {
            std::string outputFileName = FileName(path);
            const auto tailDot = outputFileName.find_last_of('.');
            if (tailDot != std::string::npos) outputFileName.erase(tailDot);
            const std::string addstr(AddName());
            autoSetAddName = addstr;
            output_str = JoinPath(tPath, outputFileName + addstr + outputExt);
        }
        CopyStr(editOutput, sizeof(editOutput), NativeSeparators(output_str));
    }
    else
    {
        CopyStr(editOutput, sizeof(editOutput), NativeSeparators(tPath));
        output_str = tPath;
    }

    output_dir = tPath;
}

void DialogEvent::OnDrop(const std::vector<std::string>& paths, float mx, float my)
{
    if (paths.empty() || ModalKind() != ModalNone) return; // a dialog window is open
    // drop on the output edit sets the output path (DropOutput), anywhere else is an input drop (DropInput)
    if (mx >= outputRectMin.x && mx <= outputRectMax.x && my >= outputRectMin.y && my <= outputRectMax.y)
    {
        // a dropped output is a folder: the file name is made from the input like Browse does
        const std::string err = IsDirectory(paths[0]) ? CheckOutputFolder(paths[0]) : T("For the output, drop a folder.");
        if (!err.empty()) { MessageBox(err, L("MessageTitleError"), IconWarning); return; }
        OnSetOutputFilePath(paths[0]);
        return;
    }
    // one input: 1 image, or 1 folder (with images and / or sub folders of images). Several dropped items:
    // the first one, in the order the file manager hands them over (Explorer / Dolphin: the order of the selection)
    const std::vector<std::string> first(1, paths[0]);
    {
        const std::string err = CheckInputPaths(first);
        if (!err.empty()) { MessageBox(err, L("MessageTitleError"), IconWarning); return; }
    }

    OnSetInputFilePath(paths[0]);


}

// ---- input / output rules (explorer, drag and drop, typed paths and Start use the same ones). "" = fine

// an input: existing files with one of the input extensions, or folders with at least one such file inside
std::string DialogEvent::CheckInputPaths(const std::vector<std::string>& paths) const
{
    if (paths.empty()) return L("MessageInputPathCheckError");
    std::string extStr;
    for (const auto& e : extList) extStr += (extStr.empty() ? "" : " ") + e;
    for (const auto& p : paths)
    {
        if (!PathExists(p)) return Format(T("This file or folder does not exist:\n%s").c_str(), NativeSeparators(p).c_str());
        if (IsDirectory(p))
        {
            bool any = false;
            std::error_code ec;
            for (auto it = fs::recursive_directory_iterator(U8Path(p), fs::directory_options::skip_permission_denied, ec);
                 !ec && it != fs::recursive_directory_iterator() && !any; it.increment(ec))
            {
                std::error_code e2;
                if (!it->is_directory(e2) && std::find(extList.begin(), extList.end(), ToLowerAscii(Extension(PathU8(it->path())))) != extList.end())
                    any = true;
            }
            if (!any) return Format(T("This folder has no images with the input file extensions (%s):\n%s").c_str(), extStr.c_str(), NativeSeparators(p).c_str());
        }
        else if (std::find(extList.begin(), extList.end(), ToLowerAscii(Extension(p))) == extList.end())
            return Format(T("This file type is not in the input file extensions (%s):\n%s").c_str(), extStr.c_str(), NativeSeparators(p).c_str());
    }
    return "";
}

// the nearest folder of a path that exists (the output folder may still have to be made)
static std::string ExistingAncestor(const std::string& p)
{
    std::string d = p;
    for (int i = 0; i < 64 && !d.empty(); i++)
    {
        if (IsDirectory(d)) return d;
        const std::string up = ParentPath(d);
        if (up == d) break;
        d = up;
    }
    return "";
}

// a folder the program can write to: a test file is made and removed
static bool CanWrite(const std::string& dir)
{
    const std::string t = JoinPath(dir, ".w2x-write-test-" + std::to_string((unsigned long long)GetCurrentProcessIdPortable()));
    FILE* fp = OpenFileU8(t, "wb");
    if (!fp) return false;
    fclose(fp);
    std::error_code ec;
    fs::remove(U8Path(t), ec);
    return true;
}

// an output: a file name with the output extension for one image, a folder for a folder / several files
std::string DialogEvent::CheckOutputPath(const std::string& out, bool singleFile, const std::string& inputFile) const
{
    if (Trim(out).empty()) return L("MessageOutputPathCheckError");
    const std::string path = AbsolutePath(Trim(out));
#ifdef _WIN32
    // < > " | ? * are never allowed; ':' only after the drive letter
    std::string bad;
    for (size_t i = 0; i < path.size(); i++)
    {
        const char c = path[i];
        if (strchr("<>\"|?*", c) || (c == ':' && i != 1) || (unsigned char)c < 32)
            if (bad.find(c) == std::string::npos) bad += c;
    }
    if (!bad.empty()) return Format(T("The output path contains characters that are not allowed: %s").c_str(), bad.c_str());
#endif
    if (singleFile)
    {
        if (IsDirectory(path)) return T("For one image the output must be a file name, not a folder.");
        if (ToLowerAscii(Extension(path)) != ToLowerAscii(outputExt))
            return Format(T("The output file name must end with %s (the output extension).").c_str(), outputExt.c_str());
        if (!inputFile.empty() && AbsolutePath(inputFile) == path) return T("The output would overwrite the input image.");
    }
    else if (PathExists(path) && !IsDirectory(path))
        return T("For a folder or several files the output must be a folder, not a file.");
    const std::string base = ExistingAncestor(singleFile ? ParentPath(path) : path);
    if (base.empty()) return Format(T("This location does not exist:\n%s").c_str(), NativeSeparators(path).c_str());
    if (!CanWrite(base)) return Format(T("The program cannot write to this folder:\n%s").c_str(), NativeSeparators(base).c_str());
    return "";
}

// an output folder chosen in the explorer
std::string DialogEvent::CheckOutputFolder(const std::string& dir) const
{
    if (!IsDirectory(dir)) return Format(T("This location does not exist:\n%s").c_str(), NativeSeparators(dir).c_str());
    if (!CanWrite(dir)) return Format(T("The program cannot write to this folder:\n%s").c_str(), NativeSeparators(dir).c_str());
    return "";
}

// ---- file / folder selection: the program's own explorer (FileBrowser), the same on windows and linux.
//      targets: 1 input, 2 output, 3 / 4 app setting fixed folders. start folder: the given one, else the home folder
//      (C:\Users\<name> on windows, /home/<name> on linux)

void DialogEvent::StartPicker(int target, bool folder, const std::string& title, const std::string& initialDir)
{
    if (fileBrowser.IsOpen()) return; // one explorer at a time (input, output or an Preferences folder)
    fileBrowserTarget = target;
    if (target == 1) fileBrowser.validate = [this](const std::vector<std::string>& p) { return CheckInputPaths(p); };
    else if (target == 2) fileBrowser.validate = [this](const std::vector<std::string>& p) { return p.empty() ? std::string() : CheckOutputFolder(p[0]); };
    else fileBrowser.validate = nullptr;
    fileBrowser.warn = [this](const std::string& text) { MessageBox(text, L("MessageTitleError"), IconWarning); };
    fileBrowser.Open(folder ? FileBrowser::ModeFolder : FileBrowser::ModeInput, title + "##picker",
        IsDirectory(initialDir) ? initialDir : HomeFolder(), folder ? std::vector<std::string>() : extList,
        L2("OK", "OK"), L2("Cancel", "Cancel"));
}

// remembered explorer folders that no longer exist are forgotten, in setting.ini too
void DialogEvent::PruneRememberedFolders()
{
    bool changed = false;
    for (std::string* p : {&lastBrowseIn, &lastBrowseOut})
        if (!p->empty() && !IsDirectory(*p)) { p->clear(); changed = true; }
    if (changed) SaveIni(false);
}

// the first folder of the list that exists; none = the user folder (C:\Users\<name> / /home/<name>)
std::string DialogEvent::FirstExistingFolder(const std::vector<std::string>& candidates) const
{
    for (const auto& c : candidates)
        if (!c.empty() && IsDirectory(c)) return c;
    return HomeFolder();
}

void DialogEvent::InputRef()
{
    // the explorer picks files and / or a folder in one go
    SyncMember(false, true);
    PruneRememberedFolders();
    // first one that still exists: fixed folder, folder of the input, last folder used, else the user folder
    const std::string init = FirstExistingFolder({useCustomDirs ? tInputDirFix : std::string(), IsDirectory(input_str) ? input_str : ParentPath(input_str), lastBrowseIn});
    StartPicker(1, false, L("MessageTitleInputDialog"), init);
}

void DialogEvent::OutputRef()
{
    SyncMember(false, true);
    PruneRememberedFolders();
    // first one that still exists: fixed folder, output folder, folder of the output, last folder used, else the user folder
    const std::string init = FirstExistingFolder({useCustomDirs ? tOutputDirFix : std::string(), output_dir, output_str.empty() ? std::string() : ParentPath(output_str), lastBrowseOut});
    StartPicker(2, true, L2("MessageTitleOutputDialog", "Please select the output folder"), init);
}

void DialogEvent::LangChange()
{
    const auto& list = lang.GetLangList();
    if (comboLang < 0 || comboLang >= (int)list.size()) return;
    lang.SetLang(list[comboLang]);
    LangName = list[comboLang].LangName;
    SetWindowTextLang();
    // texts that sit in edit boxes follow the language too
    if (!input_str_multi.empty()) CopyStr(editInput, sizeof(editInput), T(MultiFileStr));
    SaveIni(); // remembered right away (LastLanguage), not only when the program closes
}

void DialogEvent::OutExtChange()
{
    SetQuality();
    ReplaceAddString();
}

void DialogEvent::ClearOutputDir()
{
    output_dir.clear();
    SyncMember(true, true);
    if (!input_str.empty()) OnSetInputFilePath(input_str);
    else OnSetInputFilePath();
}

void DialogEvent::AppSetting()
{
    app.noOverwrite = isOutputNoOverwrite;
    CopyStr(app.inputDirFix, sizeof(app.inputDirFix), tInputDirFix);
    CopyStr(app.outputDirFix, sizeof(app.outputDirFix), tOutputDirFix);
    app.customDirs = useCustomDirs;
    app.syncgap = syncgap;
    app.postFilter = postFilter;
    app.postAR = postAR;
    app.postLinear = postLinear;
    app.nonAiLinear = nonAiLinear;
    app.preDeband = preDeband;
    app.postDither = postDither;
    app.nonAiDeband = nonAiDeband;
    app.nonAiDither = nonAiDither;
    app.vramPercent = vramPercent;
    app.ramPercent = ramPercent;
    snprintf(app.vramText, sizeof(app.vramText), "%d", vramPercent);
    snprintf(app.ramText, sizeof(app.ramText), "%d", ramPercent);
    app.vramLast = app.vramText;
    app.ramLast = app.ramText;
    appSettingOpen = true;
    if (gpuState == 0) StartGpuDetect(false);
}

// ============================================================================ startup (WM_INITDIALOG)

// setting.ini check at start (silent):
//   returns false = broken: a line that is not "key=value", a section other than [Setting], a key this program does
//                   not write (renamed / typo), a key twice, or a value outside its rules -> replaced by a first start file
//   true + missing = some keys were deleted: they get their defaults when the file is written
//   no file at all = true, missing (first start)
bool DialogEvent::CheckSettingFile(bool& missing) const
{
    missing = false;
    std::string data;
    if (!ReadTextFileUtf8(SettingPath(), data)) { missing = true; return true; }
    if (data.size() >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF)
        data.erase(0, 3);

    // ---- rules of every key SaveIni writes
    auto oneOf = [](const std::string& v, std::initializer_list<const char*> l) {
        for (const char* x : l) if (v == x) return true;
        return false;
    };
    auto rate = [](const std::string& v) {
        // "1.00", "2.5", "3": digits, at most 2 decimals, more than 0
        double d;
        return IsValidRateText(v.c_str()) && !v.empty() && v != "." && ParseDouble(v, d) && d > 0.0;
    };
    auto size = [](const std::string& v) { return v.empty() || IsIntIn(v, 1, 999999999); };
    auto bool01 = [&](const std::string& v) { return oneOf(v, {"0", "1"}); };
    std::map<std::string, std::string> kv;
    std::map<std::string, std::function<bool(const std::string&)>> rules = {
        {"LastScaleMode", [&](const std::string& v) { return oneOf(v, {"Ratio", "Width", "Height", "WidthHeight"}); }},
        {"LastScale", rate},
        {"LastScaleWidth", size},
        {"LastScaleHeight", size},
        {"LastScaleWidthHeight", [&](const std::string& v) {
            const size_t x = v.find('x');
            return v.empty() || (x != std::string::npos && size(v.substr(0, x)) && size(v.substr(x + 1)) && x > 0 && x + 1 < v.size());
        }},
        {"LastOutputExt", [](const std::string& v) {
            for (int i = 0; i < g_output_format_count; i++) if (v == std::string(".") + g_output_formats[i].ext) return true;
            return false;
        }},
        {"LastMode", [&](const std::string& v) { return oneOf(v, {"noise", "scale", "noise_scale", "non-ai-scale", "auto_scale"}); }}, // auto_scale: older versions
        {"LastNoiseLevel", [](const std::string& v) { return IsIntIn(v, 0, 3); }},
        {"LastProcess", [&](const std::string& v) { return oneOf(v, {"gpu", "cpu"}); }},
        {"LastModelType", [this](const std::string& v) {
            if (models.empty()) return v == DefaultModelType; // no models-* folder: SaveIni writes the default name
            for (const auto& m : models) if (m.type == v) return true;
            return false;
        }},
        {"LastDeviceNo", [](const std::string& v) { return IsIntIn(v, -1, 63); }},
        {"LastOutputQuality", [](const std::string&) { return true; }}, // checked with the format below
        {"LastLanguage", [this](const std::string& v) {
            for (const auto& l : lang.GetLangList()) if (l.LangName == v) return true;
            return false;
        }},
        {"LastIsOutputNoOverwrite", bool01},
        {"LastInputDirFix", [](const std::string&) { return true; }},  // any folder
        {"LastOutputDirFix", [](const std::string&) { return true; }},
        {"LastUseCustomDirs", bool01},
        {"LastBatchSize", [](const std::string& v) { return IsIntIn(v, 1, 1024); }},
        {"LastCropSize", [](const std::string& v) { return v == "0" || IsIntIn(v, 1, 65536); }},
        {"LastSyncGap", [](const std::string& v) { return IsIntIn(v, 0, 3); }},
        {"LastVramPercent", [](const std::string& v) { return IsIntIn(v, 10, 80); }},
        {"LastRamPercent", [](const std::string& v) { return IsIntIn(v, 10, 80); }},
        {"LastNonAIFilter", [](const std::string& v) {
            for (const auto& fi : g_nonAiFilters) if (v == fi.cli) return true;
            return false;
        }},
        {"LastLanczosTaps", [&](const std::string& v) { return oneOf(v, {"2", "3", "4", "8"}); }},
        {"LastJincTaps", [&](const std::string& v) { return oneOf(v, {"3", "4", "8"}); }},
        {"LastNonAIAntiRinging", [&](const std::string& v) { return oneOf(v, {"off", "relaxed", "strict"}); }},
        {"LastNonAILinearLight", bool01},
        {"LastPostFilter", [](const std::string& v) {
            for (const auto& pf : g_postFilters) if (v == pf.key) return true;
            return false;
        }},
        {"LastPostAntiRinging", [&](const std::string& v) { return oneOf(v, {"off", "relaxed", "strict"}); }},
        {"LastPostLinearLight", bool01},
        {"LastPreDeband", [&](const std::string& v) { return oneOf(v, {"off", "low", "medium", "high"}); }},
        {"LastPostDither", [&](const std::string& v) { return oneOf(v, {"off", "ordered", "error-diffusion"}); }},
        {"LastNonAIDeband", [&](const std::string& v) { return oneOf(v, {"off", "low", "medium", "high"}); }},
        {"LastNonAIDither", [&](const std::string& v) { return oneOf(v, {"off", "ordered", "error-diffusion"}); }},
        {"LastBrowserSort", [](const std::string& v) { return IsIntIn(v, 0, 1); }},
        {"LastBrowserSortDesc", bool01},
        {"LastBrowserFolderIn", [](const std::string&) { return true; }},
        {"LastBrowserFolderOut", [](const std::string&) { return true; }},
    };

    // ---- the file: [Setting] and key=value lines only, known keys, each once
    std::string section;
    std::istringstream is(data);
    std::string line;
    while (std::getline(is, line))
    {
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[')
        {
            if (line != "[Setting]") return false;
            section = "Setting";
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos || section != "Setting") return false;
        const std::string key = Trim(line.substr(0, eq)), value = Trim(line.substr(eq + 1));
        if (std::find(std::begin(LegacyBrowserKeys), std::end(LegacyBrowserKeys), key) != std::end(LegacyBrowserKeys)) { missing = true; continue; } // dropped on save
        auto r = rules.find(key);
        if (r == rules.end() || kv.count(key) || !r->second(value)) return false;
        kv[key] = value;
    }

    // ---- values that depend on each other: the quality must fit the output format
    const auto ext = kv.find("LastOutputExt");
    const OutputFormatInfo* fmt = ext != kv.end() ? find_output_format(ext->second.c_str()) : find_output_format("png");
    const auto q = kv.find("LastOutputQuality");
    if (q != kv.end())
    {
        if (fmt->has_quality ? !IsIntIn(q->second, fmt->quality_min, fmt->quality_max) : !q->second.empty()) return false;
    }

    missing = missing || kv.size() != rules.size();
    return true;
}

void DialogEvent::Create(int argc, char** argv)
{
    exeDir = GetExeDir();

    fileBrowser.tr = [this](const char* s) { return T(s); };
    lang.SetLangBaseDir(JoinPath(exeDir, LangDir));
    lang.ReadLangList(JoinPath(exeDir, LangListFileName));
    ScanModels(); // before the setting check: LastModelType must name an installed model

    // broken setting.ini (renamed key, wrong value ...): start over from a first start file; deleted keys: their
    // defaults are added when the file is written below. silent, no message
    bool settingMissing = false;
    if (!CheckSettingFile(settingMissing))
    {
        std::error_code ec;
        fs::remove(U8Path(SettingPath()), ec);
        if (PathExists(SettingPath())) WriteTextFileUtf8(SettingPath(), ""); // could not delete: empty it
        settingMissing = true;
    }

    IniFile ini;
    ini.Load(SettingPath());
    const char* S = "Setting";

    const std::string langName = ini.Get(S, "LastLanguage", "");
    {
        const auto& list = lang.GetLangList();
        size_t defaultListIndex = 0;
        for (size_t i = 0; i < list.size(); i++)
            if (list[i].FileName == lang.GetLang().FileName) { defaultListIndex = i; LangName = list[i].LangName; break; }
        if (!langName.empty())
            for (size_t i = 0; i < list.size(); i++)
                if (list[i].LangName == langName)
                {
                    defaultListIndex = i;
                    lang.SetLang(list[i]);
                    LangName = langName;
                    break;
                }
        comboLang = (int)defaultListIndex;
    }

#ifndef _WIN32
    {
        // executable bit lost (zip / ntfs copy): restore it so the converter can be started
        std::error_code ec;
        const fs::path cli = U8Path(CliPath());
        if (fs::exists(cli, ec) && access(CliPath().c_str(), X_OK) != 0)
            fs::permissions(cli, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
    }
#endif
    StartGpuDetect(false);

    {
        std::string s;
        if (ReadTextFileUtf8(JoinPath(exeDir, CropSizeListName), s))
            for (const auto& line : Split(s, '\n', true))
            {
                long n;
                if (ParseInt(Trim(line), n)) CropSizeList.push_back((int)n);
            }
    }

    std::string tScaleRatio = ini.Get(S, "LastScale", "1.00");
    std::string tScaleWidth = ini.Get(S, "LastScaleWidth", "0");
    std::string tScaleHeight = ini.Get(S, "LastScaleHeight", "0");
    std::string tScaleWidthHeight = ini.Get(S, "LastScaleWidthHeight", "0");
    std::string tScaleMode = ini.Get(S, "LastScaleMode", "Ratio");
    outputExt = ini.Get(S, "LastOutputExt", "png");
    std::string tmode = ini.Get(S, "LastMode", "noise_scale");
    noise_level = ini.GetInt(S, "LastNoiseLevel", 0);
    std::string tprocess = ini.Get(S, "LastProcess", "gpu");
    std::string tModelType = ini.Get(S, "LastModelType", DefaultModelType);
    gpu_no = ini.GetInt(S, "LastDeviceNo", -1);
    output_quality = -1;
    {
        const int num = ini.GetInt(S, "LastOutputQuality", -100);
        if (num != -100) output_quality = num;
    }
    isOutputNoOverwrite = ini.GetInt(S, "LastIsOutputNoOverwrite", 0) != 0;
    tInputDirFix = ini.Get(S, "LastInputDirFix", "");
    tOutputDirFix = ini.Get(S, "LastOutputDirFix", "");
    useCustomDirs = ini.GetInt(S, "LastUseCustomDirs", 0) != 0;
    batch_size = ini.GetInt(S, "LastBatchSize", 2);
    std::string tCrop = ini.Get(S, "LastCropSize", "0");
    if (!IsIntTextIn(tCrop, 0, MaxSplitSize)) tCrop = atoi(tCrop.c_str()) > MaxSplitSize ? std::to_string(MaxSplitSize) : "0"; // at most 512 (older versions allowed more)
    syncgap = std::min(3, std::max(0, ini.GetInt(S, "LastSyncGap", 3)));
    vramPercent = std::min(80, std::max(20, ini.GetInt(S, "LastVramPercent", 60)));
    ramPercent = std::min(80, std::max(20, ini.GetInt(S, "LastRamPercent", 60)));
    {
        auto arIndex = [](const std::string& v) { return v == "strict" ? 2 : v == "relaxed" ? 1 : 0; };
        const std::string tf = ini.Get(S, "LastNonAIFilter", g_nonAiFilters[DefaultNonAiFilter].cli);
        nonAiFilter = DefaultNonAiFilter;
        for (int i = 0; i < NonAiFilterCount; i++) if (tf == g_nonAiFilters[i].cli) nonAiFilter = i;
        const int lt = ini.GetInt(S, "LastLanczosTaps", 3), jt = ini.GetInt(S, "LastJincTaps", 3);
        lanczosTaps = lt == 2 || lt == 4 || lt == 8 ? lt : 3;
        jincTaps = jt == 4 || jt == 8 ? jt : 3;
        nonAiAR = arIndex(ini.Get(S, "LastNonAIAntiRinging", "off"));
        nonAiLinear = ini.GetInt(S, "LastNonAILinearLight", 0) != 0;
        const std::string tp = ini.Get(S, "LastPostFilter", g_postFilters[0].key);
        postFilter = 0;
        for (int i = 0; i < PostFilterCount; i++) if (tp == g_postFilters[i].key) postFilter = i;
        postAR = arIndex(ini.Get(S, "LastPostAntiRinging", "off"));
        postLinear = ini.GetInt(S, "LastPostLinearLight", 0) != 0;
        auto debandIndex = [](const std::string& v) { return v == "high" ? 3 : v == "medium" ? 2 : v == "low" ? 1 : 0; };
        auto ditherIndex = [](const std::string& v) { return v == "error-diffusion" ? 2 : v == "ordered" ? 1 : 0; };
        preDeband = debandIndex(ini.Get(S, "LastPreDeband", "off"));
        postDither = ditherIndex(ini.Get(S, "LastPostDither", "off"));
        nonAiDeband = debandIndex(ini.Get(S, "LastNonAIDeband", "off"));
        nonAiDither = ditherIndex(ini.Get(S, "LastNonAIDither", "off"));
    }
    {
        // the explorer (FileBrowser) as it was left
        FileBrowser::Prefs& bp = fileBrowser.prefs;
        bp.sortColumn = std::min(1, std::max(0, ini.GetInt(S, "LastBrowserSort", 0)));
        bp.sortDescending = ini.GetInt(S, "LastBrowserSortDesc", 0) != 0;
        lastBrowseIn = ini.Get(S, "LastBrowserFolderIn", "");
        lastBrowseOut = ini.Get(S, "LastBrowserFolderOut", "");
    }

    double tempScale;
    if (!ParseDouble(tScaleRatio, tempScale) || tempScale <= 0.0) tScaleRatio = "1.00";
    long tl;
    if (!ParseInt(tScaleWidth, tl) || tl <= 0) tScaleWidth = "";
    if (!ParseInt(tScaleHeight, tl) || tl <= 0) tScaleHeight = "";
    if (!outputExt.empty() && outputExt[0] != '.') outputExt = "." + outputExt;
    if (!(0 <= noise_level && noise_level <= 3)) noise_level = 0;
    process = tprocess == "cpu" ? "cpu" : "gpu";

    modelType = 0;
    for (size_t i = 0; i < models.size(); i++)
        if (models[i].type == FallbackModelType) modelType = (int)i;
    for (size_t i = 0; i < models.size(); i++)
        if (models[i].type == DefaultModelType) modelType = (int)i;
    for (size_t i = 0; i < models.size(); i++)
        if (models[i].type == tModelType) modelType = (int)i;
    comboModel = modelType;

    if (tScaleMode == "Ratio") radioScale = eScaleTypeRatio;
    else if (tScaleMode == "Width") radioScale = eScaleTypeWidth;
    else if (tScaleMode == "Height") radioScale = eScaleTypeHeight;
    else radioScale = eScaleTypeWidthHeight;

    radioNoise = noise_level;

    if (tmode == "non-ai-scale") radioMode = 3;
    else if (tmode == "noise") radioMode = 2;
    else if (tmode == "scale") radioMode = 1;
    else radioMode = 0; // noise_scale (also the removed auto_scale of older versions)

    // crop (split) size list without an input image
    isSetInitCrop = false;
    comboCrop[0] = 0;
    SetCropSizeList("");
    CopyStr(comboCrop, sizeof(comboCrop), tCrop);

    if (!(1 <= batch_size && batch_size <= MaxBatchSizeList)) batch_size = std::min(MaxBatchSizeList, std::max(1, batch_size)); // at most 20 (older versions allowed more)
    CopyStr(comboBatch, sizeof(comboBatch), std::to_string(batch_size));

    SetScaleRatioText(tScaleRatio); // older settings stored 6 decimals: shown rounded to 2
    CopyStr(editScaleWidth, sizeof(editScaleWidth), tScaleWidth);
    CopyStr(editScaleHeight, sizeof(editScaleHeight), tScaleHeight);
    SetScaleWHText(tScaleWidthHeight);
    CopyStr(editExtList, sizeof(editExtList), ExtListDisplay());

    if (useCustomDirs && !tOutputDirFix.empty() && PathExists(tOutputDirFix))
    {
        output_dir = tOutputDirFix;
        CopyStr(editOutput, sizeof(editOutput), output_dir);
    }

    outExtIndex = 0;
    for (int i = 0; i < g_output_format_count; i++)
        if (std::string(".") + g_output_formats[i].ext == outputExt) { outExtIndex = i; break; }

    if (output_quality >= 0)
        CopyStr(editQuality, sizeof(editQuality), std::to_string(output_quality));

    SetQuality(output_quality < 0);

    FixModeForModel();

    // first start, a replaced (broken) file or deleted keys: write setting.ini now with every key, so it holds the
    // language in use (English on a first start) and all defaults from the beginning, not only after closing
    if (langName != LangName || settingMissing) SaveIni();
    PruneRememberedFolders();

    isSetInitCrop = false;

    // images / folders given on the command line (Explorer "Open with", a file manager's %F, another program's
    // "Edit in ...", RePicturer "photo.tif"): taken like the Browse button takes them, checked like a drop
    std::vector<std::string> startPaths;
    for (int i = 1; i < argc; i++)
        if (argv[i] && argv[i][0])
        {
            // typed relative to the terminal's folder: made absolute, the converter runs in another folder
            std::error_code ec;
            const fs::path abs = fs::absolute(U8Path(argv[i]), ec);
            startPaths.push_back(ec ? std::string(argv[i]) : PathU8(abs.lexically_normal()));
        }
    if (!startPaths.empty())
    {
        const std::string err = CheckInputPaths(startPaths);
        if (!err.empty()) MessageBox(err, L("MessageTitleError"), IconWarning);
        else ApplyPicked(1, startPaths);
    }
}

// ============================================================================ drawing helpers

namespace
{
    float g_s = 1.0f;

    ImVec2 P(float x, float y) { return ImVec2(x * DLU_X * g_s, y * DLU_Y * g_s); }
    float W(float w) { return w * DLU_X * g_s; }
    float H(float h) { return h * DLU_Y * g_s; }

    ImU32 LineColor() { return ImGui::GetColorU32(ImGuiCol_Border); }

    // ---- labels fit their space in every language: a text that is too long first gets a smaller font (down to 75 %),
    //      then it is cut with "..." and the full text is shown as a tooltip
    float g_fitRight = 0; // dialog-unit right edge for radio / check labels: inner edge of the last group box
    float extListSize = 13; // font size the input file extension list is drawn at (set every frame)

    float TextW(const std::string& s, float size) { return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, s.c_str()).x; }

    struct FitLabel { std::string text; float size; bool cut; bool fits; };
    FitLabel Fit(const std::string& s, float avail)
    {
        const float fs = ImGui::GetFontSize();
        FitLabel f{s, fs, false, true};
        if (avail <= 0 || TextW(s, fs) <= avail) return f;
        f.fits = false;
        f.size = std::max(std::floor(fs * 0.75f), std::floor(fs * avail / TextW(s, fs)));
        if (TextW(s, f.size) <= avail) return f;
        std::string t = s;
        while (!t.empty() && TextW(t + "...", f.size) > avail)
        {
            size_t n = t.size() - 1; // drop one utf-8 character
            while (n > 0 && ((unsigned char)t[n] & 0xC0) == 0x80) n--;
            t.erase(n);
        }
        f.text = t + "...";
        f.cut = true;
        return f;
    }

    // a fitted text drawn at a screen position (left aligned, top)
    void DrawFit(const FitLabel& f, ImVec2 pos, const std::string& full)
    {
        ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), f.size, pos, ImGui::GetColorU32(ImGuiCol_Text), f.text.c_str());
        if (f.cut && ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + TextW(f.text, f.size), pos.y + f.size)))
            TooltipText("%s", full.c_str());
    }

    void GroupBox(const std::string& title, float x, float y, float w, float h, bool center = false)
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetWindowPos();
        ImVec2 p0 = ImVec2(o.x + x * DLU_X * g_s, o.y + y * DLU_Y * g_s);
        ImVec2 p1 = ImVec2(p0.x + W(w), p0.y + H(h));
        const float fh = ImGui::GetFontSize();
        const float top = p0.y + fh * 0.5f;
        float tx = p0.x + 6 * g_s;
        const FitLabel f = Fit(title, (p1.x - 6 * g_s) - tx);
        const float tw = TextW(f.text, f.size);
        if (center) tx = p0.x + (W(w) - tw) * 0.5f;
        dl->AddLine(ImVec2(p0.x, top), ImVec2(tx - 2 * g_s, top), LineColor());
        if (tx + tw + 2 * g_s < p1.x)
            dl->AddLine(ImVec2(tx + tw + 2 * g_s, top), ImVec2(p1.x, top), LineColor());
        dl->AddLine(ImVec2(p0.x, top), ImVec2(p0.x, p1.y), LineColor());
        dl->AddLine(ImVec2(p1.x, top), ImVec2(p1.x, p1.y), LineColor());
        dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p1.x, p1.y), LineColor());
        DrawFit(f, ImVec2(tx, top - f.size * 0.5f), title);
        g_fitRight = x + w - 4;
    }

    // mouse over a dialog-unit rectangle (tooltips for composite controls)
    bool HoverRect(float x, float y, float w, float h)
    {
        ImVec2 o = ImGui::GetWindowPos();
        ImVec2 a(o.x + x * DLU_X * g_s, o.y + y * DLU_Y * g_s);
        return ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
               ImGui::IsMouseHoveringRect(a, ImVec2(a.x + W(w), a.y + H(h)));
    }

    // static text centered in a box (CTEXT)
    void CText(const std::string& text, float x, float y, float w, float h)
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 o = ImGui::GetWindowPos();
        std::vector<std::string> lines = Split(text, '\n', false);
        const float lh = ImGui::GetTextLineHeight();
        float total = lh * lines.size();
        float cy = o.y + y * DLU_Y * g_s + (H(h) - total) * 0.5f;
        for (const auto& l : lines)
        {
            const FitLabel f = Fit(l, W(w));
            const float tw = TextW(f.text, f.size);
            (void)dl;
            DrawFit(f, ImVec2(o.x + x * DLU_X * g_s + (W(w) - tw) * 0.5f, cy + (lh - f.size) * 0.5f), l);
            cy += lh;
        }
    }

    // left aligned static text; right = dialog-unit edge it must not cross (0 = no limit)
    void LText(const std::string& text, float x, float y, float right = 0)
    {
        const FitLabel f = Fit(text, right > 0 ? W(right - x) : 0);
        ImVec2 o = ImGui::GetWindowPos();
        const float fs = ImGui::GetFontSize();
        DrawFit(f, ImVec2(o.x + P(x, y).x, o.y + P(x, y).y + (fs - f.size) * 0.5f), text);
    }

    // label of a field row (14 high, like Edit / Combo): vertically centred on the field; right = edge it must not cross
    // a label ending at 'right' (next to the field it names)
    void RightLabel(const std::string& text, float x, float y, float right)
    {
        const FitLabel f = Fit(text, W(right - x));
        const ImVec2 o = ImGui::GetWindowPos();
        DrawFit(f, ImVec2(o.x + P(right, 0).x - TextW(f.text, f.size), o.y + P(0, y).y + (H(14) - f.size) * 0.5f), text);
    }

    void RowLabel(const std::string& text, float x, float y, float right)
    {
        const FitLabel f = Fit(text, W(right - x));
        const ImVec2 o = ImGui::GetWindowPos();
        DrawFit(f, ImVec2(o.x + P(x, 0).x, o.y + P(0, y).y + (H(14) - f.size) * 0.5f), text);
    }

    // vertically center a frame of the current font inside a dialog-unit box
    void At(float x, float y, float h)
    {
        ImVec2 p = P(x, y);
        p.y += (H(h) - ImGui::GetFrameHeight()) * 0.5f;
        ImGui::SetCursorPos(p);
    }

    // h = 0: a field-high button, vertically centred in a 12 high row at y (like At)
    bool Button(const std::string& label, const char* id, float x, float y, float w, float h, bool enabled = true)
    {
        if (h > 0) ImGui::SetCursorPos(P(x, y));
        else At(x, y, 12);
        ImGui::BeginDisabled(!enabled);
        const FitLabel f = Fit(label, W(w) - ImGui::GetStyle().FramePadding.x * 2);
        if (!f.fits) ImGui::PushFont(nullptr, f.size);
        bool r = ImGui::Button((f.text + "##" + id).c_str(), ImVec2(W(w), h > 0 ? H(h) : ImGui::GetFrameHeight()));
        if (!f.fits) ImGui::PopFont();
        if (f.cut && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) TooltipText("%s", label.c_str());
        ImGui::EndDisabled();
        return r;
    }

    // "?" button: square, exactly as tall as the drop-down / edit box beside it, right edge at x + w (dialog units)
    bool HelpButton(const char* id, float x, float y, float w)
    {
        const float fh = ImGui::GetFrameHeight();
        At(x, y, 14);
        ImGui::SetCursorPosX(P(x + w, 0).x - fh);
        return ImGui::Button((std::string("?##") + id).c_str(), ImVec2(fh, fh));
    }

    // small button beside an edit box: as tall as the edit box
    bool InlineButton(const char* label, const char* id, float x, float y, float w)
    {
        At(x, y, 14);
        return ImGui::Button((std::string(label) + "##" + id).c_str(), ImVec2(W(w), ImGui::GetFrameHeight()));
    }

    // radio button / check box whose label is fitted to the space up to `right` (dialog units, 0 = last group box)
    template <class Widget>
    bool FittedToggle(const std::string& label, const char* id, float x, float y, float right, Widget widget)
    {
        ImGui::SetCursorPos(ImVec2(P(x, y).x, P(x, y).y + (H(10) - ImGui::GetFrameHeight()) * 0.5f));
        const float r = right > 0 ? right : g_fitRight;
        const float avail = r > 0 ? W(r) - P(x, y).x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x : 0;
        const FitLabel f = Fit(label, avail);
        if (f.fits) return widget((label + "##" + id).c_str());
        // smaller / cut label drawn next to the box; clicking it works like clicking the box
        bool changed = widget((std::string("##") + id).c_str());
        ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float fh = ImGui::GetFrameHeight();
        ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), f.size, ImVec2(pos.x, pos.y + (fh - f.size) * 0.5f),
            ImGui::GetColorU32(ImGuiCol_Text), f.text.c_str());
        if (ImGui::InvisibleButton((std::string("##lbl") + id).c_str(), ImVec2(std::max(1.0f, TextW(f.text, f.size)), fh)))
            changed |= widget(nullptr);
        if (f.cut && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) TooltipText("%s", label.c_str());
        return changed;
    }

    // the value of a text field drawn in its middle: ImGui has no centred input, so the left padding takes half of
    // the free width (a value longer than the field starts at the normal padding)
    struct CenterText
    {
        CenterText(const char* text, float widthPx)
        {
            const ImGuiStyle& st = ImGui::GetStyle();
            const float pad = std::max(st.FramePadding.x, std::floor((widthPx - ImGui::CalcTextSize(text).x) * 0.5f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad, st.FramePadding.y));
        }
        ~CenterText() { ImGui::PopStyleVar(); }
    };

    bool Edit(const char* id, char* buf, size_t n, float x, float y, float w, float h, bool enabled = true, ImGuiInputTextFlags flags = 0)
    {
        At(x, y, h);
        ImGui::SetNextItemWidth(W(w));
        ImGui::BeginDisabled(!enabled);
        CenterText ct(buf, W(w));
        bool r = ImGui::InputText(id, buf, n, flags);
        ImGui::EndDisabled();
        return r;
    }

    // widget(nullptr) = the label was clicked
    // locked: drawn like a normal option but it does not light up on hover / press (the only choice, always selected)
    bool Radio(const std::string& label, const char* id, int* v, int value, float x, float y, bool enabled = true, float right = 0, bool locked = false)
    {
        ImGui::BeginDisabled(!enabled);
        if (locked)
        {
            ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
            ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
        }
        bool r = FittedToggle(label, id, x, y, right, [&](const char* l) {
            if (!l) { const bool c = *v != value; *v = value; return c; }
            return ImGui::RadioButton(l, v, value);
        });
        if (locked) { ImGui::PopStyleColor(2); *v = value; r = false; }
        ImGui::EndDisabled();
        return r;
    }

    bool Check(const std::string& label, const char* id, bool* v, float x, float y, bool enabled = true, float right = 0)
    {
        ImGui::BeginDisabled(!enabled);
        bool r = FittedToggle(label, id, x, y, right, [&](const char* l) {
            if (!l) { *v = !*v; return true; }
            return ImGui::Checkbox(l, v);
        });
        ImGui::EndDisabled();
        return r;
    }

    // the list of a drop-down opens right under its box: at most 20 rows, shorter with a scrollbar when the window
    // has less room below (otherwise ImGui moves it next to or over the box to keep it inside the window)
    float g_nextListMinW = 0; // set before a Combo: the list is at least this wide (dialog pixels), used once
    int g_nextListRows = 20;  // set before a Combo: at most this many rows, used once
    void ListUnderBox(float boxBottom, float minW, float maxW)
    {
        const ImGuiStyle& st = ImGui::GetStyle();
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        minW = std::max(minW, g_nextListMinW);
        maxW = std::max(maxW, minW);
        const float large = (ImGui::GetFontSize() + st.ItemSpacing.y) * g_nextListRows - st.ItemSpacing.y + st.WindowPadding.y * 2;
        g_nextListMinW = 0;
        g_nextListRows = 20;
        const float room = vp->WorkPos.y + vp->WorkSize.y - st.DisplaySafeAreaPadding.y - boxBottom - 1;
        ImGui::SetNextWindowSizeConstraints(ImVec2(minW, 0), ImVec2(maxW, std::max(ImGui::GetFontSize() * 2, std::min(large, room))));
    }

    // previewText: what the closed box shows instead of the selected item (nullptr = the item)
    bool Combo(const char* id, int* cur, const std::vector<std::string>& items, float x, float y, float w, bool enabled = true,
               const std::string* previewText = nullptr, const std::vector<std::string>* shortItems = nullptr,
               const std::vector<std::string>* itemTips = nullptr)
    {
        At(x, y, 14);
        ImGui::SetNextItemWidth(W(w));
        ImGui::BeginDisabled(!enabled);
        bool changed = false;
        const std::string preview = previewText ? *previewText : (*cur >= 0 && *cur < (int)items.size()) ? items[*cur] : std::string();
        // the selected text is drawn by hand: centred in the box left of the arrow, fitted when it is too long
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        const float fh = ImGui::GetFrameHeight();
        const float padX = ImGui::GetStyle().FramePadding.x;
        const float textL = p0.x + padX, textR = p0.x + W(w) - fh - padX;
        ListUnderBox(p0.y + fh, W(w), FLT_MAX);
        if (ImGui::BeginCombo(id, "", ImGuiComboFlags_HeightLarge))
        {
            ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.5f, 0.5f));
            for (int i = 0; i < (int)items.size(); i++)
            {
                if (ImGui::Selectable(items[i].c_str(), i == *cur)) { if (*cur != i) changed = true; *cur = i; }
                if (itemTips && i < (int)itemTips->size() && ImGui::IsItemHovered()) TooltipText("%s", (*itemTips)[i].c_str());
                if (i == *cur) ImGui::SetItemDefaultFocus();
            }
            ImGui::PopStyleVar();
            ImGui::EndCombo();
        }
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        // too long at the normal size: the short form (full name in the list and the tooltip)
        const bool useShort = shortItems && !previewText && *cur >= 0 && *cur < (int)shortItems->size() &&
            ImGui::CalcTextSize(preview.c_str()).x > textR - textL;
        const std::string shown = useShort ? (*shortItems)[*cur] : preview;
        const FitLabel f = Fit(shown, textR - textL);
        const float tw = TextW(f.text, f.size);
        dl->PushClipRect(ImVec2(textL, p0.y), ImVec2(textR, p0.y + fh), true);
        dl->AddText(ImGui::GetFont(), f.size, ImVec2(std::max(textL, (textL + textR - tw) * 0.5f), p0.y + (fh - f.size) * 0.5f),
            ImGui::GetColorU32(ImGuiCol_Text), f.text.c_str());
        dl->PopClipRect();
        if ((f.cut || useShort) && hovered && !ImGui::IsPopupOpen(id)) TooltipText("%s", preview.c_str());
        ImGui::EndDisabled();
        return changed;
    }

    // editable combo box (CBS_DROPDOWN): text field + list
    bool EditCombo(const char* id, char* buf, size_t n, const std::vector<std::string>& items, float x, float y, float w, bool enabled = true,
                   ImGuiInputTextCallback cb = nullptr, void* ud = nullptr)
    {
        At(x, y, 14);
        ImGui::BeginDisabled(!enabled);
        const float bw = ImGui::GetFrameHeight();
        ImGui::SetNextItemWidth(W(w) - bw);
        bool changed;
        {
            CenterText ct(buf, W(w) - bw);
            changed = cb ? ImGui::InputText((std::string("##edit") + id).c_str(), buf, n,
                                            ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackEdit, cb, ud)
                         : ImGui::InputText((std::string("##edit") + id).c_str(), buf, n, ImGuiInputTextFlags_CharsDecimal);
        }
        ImGui::SameLine(0, 0);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
        // the list is as wide as the text field + arrow, right-aligned to the arrow (so it starts under the field), like the language list
        ListUnderBox(ImGui::GetItemRectMax().y, W(w), W(w));
        if (ImGui::BeginCombo(id, nullptr, ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft | ImGuiComboFlags_HeightLarge))
        {
            ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.5f, 0.5f));
            for (const auto& it : items)
            {
                const bool sep = it == CropSeparator;
                if (sep) { ImGui::Separator(); continue; }
                if (ImGui::Selectable(it.c_str(), it == buf)) { snprintf(buf, n, "%s", it.c_str()); changed = true; }
            }
            ImGui::PopStyleVar();
            ImGui::EndCombo();
        }
        ImGui::PopStyleVar();
        ImGui::EndDisabled();
        return changed;
    }

}

// ============================================================================ frame

void DialogEvent::Draw(float scale)
{
    g_s = scale;
    g_fitRight = 0;
    HandleEvents();

    ImGuiViewport* vp = ImGui::GetMainViewport();
    // content column: 665 dialog units wide at the current scale, centred horizontally, pinned to the top
    {
        const float colW = std::min(vp->Size.x, 665.0f * DLU_X * scale);
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + std::floor((vp->Size.x - colW) * 0.5f), vp->Pos.y));
        ImGui::SetNextWindowSize(ImVec2(colW, vp->Size.y));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);

    // a dialog (app setting, message, browser ...) is open in its own window: the main window waits for it
    ImGui::BeginDisabled(ModalKind() != ModalNone);
    DrawMain(scale);
    ImGui::EndDisabled();

    if (!fileBrowser.IsOpen() && (fileBrowserTarget == 3 || fileBrowserTarget == 4))
    {
        // browser closed (ok or cancel) while editing the app settings: the settings window comes back
        fileBrowserTarget = 0;
    }

    ImGui::End();
}

// ============================================================================ converter messages in the ui language

// "%s (tile %s)" against "GeForce GTX 1050 (tile auto)": the parts in place of %s, false when the text does not fit
static bool MatchPattern(const std::string& pat, const std::string& text, std::vector<std::string>& caps)
{
    caps.clear();
    std::vector<std::string> pieces;
    for (size_t pos = 0;;)
    {
        const size_t q = pat.find("%s", pos);
        pieces.push_back(pat.substr(pos, q == std::string::npos ? std::string::npos : q - pos));
        if (q == std::string::npos) break;
        pos = q + 2;
    }
    if (pieces.size() < 2) return false;
    const std::string& first = pieces.front();
    const std::string& last = pieces.back();
    if (text.size() < first.size() + last.size() || text.compare(0, first.size(), first) != 0 ||
        text.compare(text.size() - last.size(), last.size(), last) != 0)
        return false;
    size_t pos = first.size();
    const size_t end = text.size() - last.size();
    for (size_t i = 1; i + 1 < pieces.size(); i++)
    {
        const size_t q = text.find(pieces[i], pos + 1); // every %s is at least one character
        if (q == std::string::npos || q > end) return false;
        caps.push_back(text.substr(pos, q - pos));
        pos = q + pieces[i].size();
    }
    if (end <= pos) return false;
    caps.push_back(text.substr(pos, end - pos));
    return true;
}

// a message of the converter (failure detail, error, device name ...) in the ui language: fixed texts are looked up,
// texts with names / numbers in them are matched against the "...%s..." patterns of the language files
std::string DialogEvent::TranslateDetail(const std::string& d) const
{
    if (d.empty()) return d;
    const std::string t = T(d.c_str());
    if (t != d) return t;
    // the patterns: english keys with %s, the longest (most specific) first
    std::vector<std::string> patterns;
    for (const auto& kv : lang.DefaultMap())
        if (kv.first.find("%s") != std::string::npos && kv.first != "%s: %s") patterns.push_back(kv.first);
    std::sort(patterns.begin(), patterns.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
    std::vector<std::string> caps;
    for (const auto& p : patterns)
    {
        if (!MatchPattern(p, d, caps)) continue;
        std::string out = T(p.c_str()), res;
        size_t i = 0;
        for (size_t pos = 0;;)
        {
            const size_t q = out.find("%s", pos);
            if (q == std::string::npos) { res += out.substr(pos); break; }
            res += out.substr(pos, q - pos) + (i < caps.size() ? TranslateDetail(caps[i]) : std::string());
            i++;
            pos = q + 2;
        }
        return res;
    }
    return d;
}

// "models-cunet/noise1_scale2.0x (x2) -> resize 100x100 to 200x200"
std::string DialogEvent::TranslatePlan(std::string d) const
{
    const std::string nonet = "no network";
    if (d.rfind(nonet, 0) == 0) d = T(nonet.c_str()) + d.substr(nonet.size());
    if (d.rfind("filter ", 0) == 0)
    {
        const size_t e = d.find(' ', 7);
        const std::string cli = d.substr(7, e == std::string::npos ? std::string::npos : e - 7);
        for (const auto& fi : g_nonAiFilters)
            if (cli == fi.cli) d = T("Filter") + ": " + T(fi.title) + (e == std::string::npos ? std::string() : d.substr(e));
    }
    const size_t r = d.find("resize ");
    if (r == std::string::npos) return d;
    const size_t to = d.find(" to ", r);
    if (to == std::string::npos) return d;
    const size_t end = d.find(" (", to);
    const std::string a = d.substr(r + 7, to - (r + 7));
    const std::string b = d.substr(to + 4, end == std::string::npos ? std::string::npos : end - (to + 4));
    std::string out = d.substr(0, r) + Format(T("resize %s to %s").c_str(), a.c_str(), b.c_str());
    if (end != std::string::npos) out += " " + T(d.substr(end + 1).c_str());
    return out;
}

// ============================================================================ dialogs in their own os windows

int DialogEvent::ModalKind() const
{
    if (!msgBoxes.empty()) return ModalMessage;
    if (fileBrowser.IsOpen()) return ModalBrowser;
    if (appSettingOpen) return ModalAppSetting;
    if (resetConfirmRequest) return ModalReset;
    return ModalNone;
}

std::string DialogEvent::ModalTitle(int kind) const
{
    switch (kind)
    {
    case ModalMessage: return msgBoxes.empty() ? std::string(APP_NAME) : msgBoxes.front().title;
    case ModalBrowser: return fileBrowser.Title();
    case ModalAppSetting: return L("IDC_BUTTON_APP_SETTING");
    case ModalReset: return L2("MessageResetTitle", "Reset to Default");
    }
    return APP_NAME;
}

// the window's own close button = Cancel / OK of a message
void DialogEvent::CloseModal(int kind)
{
    if (kind == ModalMessage && !msgBoxes.empty()) msgBoxes.pop_front();
    else if (kind == ModalBrowser) fileBrowser.Close();
    else if (kind == ModalAppSetting) appSettingOpen = false;
    else if (kind == ModalReset) resetConfirmRequest = false;
}

void DialogEvent::DrawModal(int kind, float scale, ImVec2& fitSize)
{
    g_s = scale;
    g_fitRight = 0;
    fitSize = ImVec2(0, 0);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    if (kind == ModalBrowser)
    {
        // resizable window, the browser fills it
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::Begin("##browserhost", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        const bool accepted = fileBrowser.Draw(scale);
        if (accepted)
        {
            if (fileBrowserTarget == 1) lastBrowseIn = fileBrowser.CurrentFolder();
            else if (fileBrowserTarget == 2) lastBrowseOut = fileBrowser.CurrentFolder();
        }
        if (!fileBrowser.IsOpen()) SaveIni(false); // sort, last folders kept
        ImGui::End();
        if (accepted) OnBrowserAccepted();
        return;
    }
    // fixed dialogs: the os window is sized to fit the content (fitSize)
    // the window fills the os window; the os window takes the size of the content. (an auto-resize window cannot be
    // used to measure: imgui limits it to the os window it is in, which made the dialog shrink to nothing)
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##modal", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (kind == ModalMessage) DrawMessageBoxes(scale);
    else if (kind == ModalAppSetting) DrawAppSetting(scale);
    else if (kind == ModalReset) DrawResetConfirm(scale);
    const ImGuiWindow* win = ImGui::GetCurrentWindow();
    // ContentSize is the size of everything drawn (last frame), whatever the window size; 0 on the very first frame
    if (win->ContentSize.x > 0 && win->ContentSize.y > 0)
        fitSize = ImVec2(win->ContentSize.x + ImGui::GetStyle().WindowPadding.x * 2, win->ContentSize.y + ImGui::GetStyle().WindowPadding.y * 2);
    ImGui::End();
}

void DialogEvent::OnBrowserAccepted()
{
    ApplyPicked(fileBrowserTarget, fileBrowser.Result());
}

// paths chosen in a system dialog or the built-in browser
void DialogEvent::ApplyPicked(int target, const std::vector<std::string>& r)
{
    {
        const int fileBrowserTarget = target;
        if (fileBrowserTarget == 1 && !r.empty())
        {
            input_str.clear();
            input_str_multi.clear();
            if (r.size() == 1) OnSetInputFilePath(r[0]);
            else { input_str_multi = r; OnSetInputFilePath(); }

        }
        else if (fileBrowserTarget == 2 && !r.empty())
            OnSetOutputFilePath(r[0]);
        else if (fileBrowserTarget == 3 && !r.empty())
            CopyStr(app.inputDirFix, sizeof(app.inputDirFix), NativeSeparators(r[0]));
        else if (fileBrowserTarget == 4 && !r.empty())
            CopyStr(app.outputDirFix, sizeof(app.outputDirFix), NativeSeparators(r[0]));
        if (target == 3 || target == 4) this->fileBrowserTarget = 0;
    }
}

void DialogEvent::DrawMain(float s)
{
    const bool running = processThread.joinable();

    // ---- Input/Output Settings
    GroupBox(L("IDC_STATIC_IO_SETTING"), 7, 7, 651, 86);
    CText(L("IDC_STATIC_INPUT_PATH"), 13, 20, 81, 20);

    {
        At(98, 24, 12);
        ImGui::SetNextItemWidth(W(496));
        if (ImGui::InputText("##input", editInput, sizeof(editInput)))
        {
            input_str_multi.clear();
            input_str = editInput;
        }
        inputRectMin = ImGui::GetItemRectMin();
        inputRectMax = ImGui::GetItemRectMax();
        if (ImGui::IsItemDeactivatedAfterEdit() && PathExists(editInput))
            OnSetInputFilePath(std::string(editInput));
    }
    if (Button(L("IDC_BUTTON_INPUT_REF"), "inref", 600, 24, 54, 0)) InputRef();


    CText(L("IDC_STATIC_OUTPUT_PATH"), 13, 43, 81, 8);
    {
        At(98, 41, 12);
        ImGui::SetNextItemWidth(W(496));
        if (ImGui::InputText("##output", editOutput, sizeof(editOutput))) output_str = editOutput;
        outputRectMin = ImGui::GetItemRectMin();
        outputRectMax = ImGui::GetItemRectMax();
    }
    if (Button(L("IDC_BUTTON_OUTPUT_REF"), "outref", 600, 41, 54, 0)) OutputRef();

    {
        // fixed by the program: plain text, the box wraps it (6 units on each side, at most up to Output extension)
        const float textW = ImGui::CalcTextSize(editExtList).x / (DLU_X * g_s);
        const float boxW = std::min(195.0f, std::ceil(textW) + 12);
        GroupBox(L("IDC_STATIC_TANS_EXT_LIST"), 13, 57, boxW, 31);
        RowLabel(editExtList, 19, 69, 13 + boxW - 5);
        extListSize = Fit(editExtList, W(13 + boxW - 5 - 19)).size; // the 8-bit text uses the same size
    }

    GroupBox(L("IDC_STATIC_OUTPUT_EXT"), 212, 57, 78, 30);
    {
        std::vector<std::string> items;
        for (int i = 0; i < g_output_format_count; i++)
        {
            std::string e = g_output_formats[i].ext; // shown upper case only
            for (char& c : e) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
            items.push_back(e);
        }
        if (Combo("##outext", &outExtIndex, items, 218, 69, 66)) OutExtChange();
    }

    GroupBox(qualityTitle.empty() ? L("IDC_STATIC_OUTPUT_QUALITY") : qualityTitle, 295, 57, 94, 30);
    {
        // whole numbers in the format's range only (jpg 0-100, webp 1-101, tga 0-1), no leading zero
        At(300, 69, 14);
        ImGui::SetNextItemWidth(W(84));
        ImGui::BeginDisabled(!qualityEnabled);
        const bool wasActive = ImGui::GetActiveID() == ImGui::GetID("##quality");
        if (!wasActive) qualityLastValid = editQuality; // text set by the program (format change, settings)
        CenterText ctq(editQuality, W(84));
        ImGui::InputText("##quality", editQuality, sizeof(editQuality),
            ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackEdit, &DialogEvent::QualityCallback, this);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && outExtIndex >= 0 && outExtIndex < g_output_format_count)
        {
            // what the value means for the chosen format
            const std::string ext = g_output_formats[outExtIndex].ext;
            std::string tip;
            if (ext == "jpg") tip = T("JPG quality: 0-100. Higher = better quality and bigger file. Default 100.");
            else if (ext == "webp") tip = T("WebP quality: 1-100 = lossy (higher = better quality, bigger file), 101 = lossless. Default 101.");
            else if (ext == "tga") tip = T("TGA: 0 = no compression, 1 = RLE compression (lossless, smaller file). Default 0.");
            else
            {
                std::string up = ext;
                for (char& c : up) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
                tip = Format(T("%s has no quality setting.").c_str(), up.c_str());
            }
            TooltipText("%s", tip.c_str());
        }
        if (qualityWarn)
        {
            qualityWarn = false;
            ShowQualityWarning();
        }
    }

    GroupBox(L("IDC_STATIC_OUTPUT_DEPTH"), 395, 57, 76, 29, true);
    {
        // fixed at 8 bit: plain text like the input file extensions, the reason in the tooltip
        // same row and text size as the input file extensions, centered in the box
        const std::string depth = T("8-bit");
        const FitLabel f{depth, extListSize, false, true};
        const ImVec2 o = ImGui::GetWindowPos();
        DrawFit(f, ImVec2(o.x + P(395, 0).x + (W(76) - TextW(depth, extListSize)) * 0.5f, o.y + P(0, 69).y + (H(14) - extListSize) * 0.5f), depth);
        if (HoverRect(395, 57, 76, 29))
            TooltipText("%s", T("RePicturer only supports 8-bit output.\n"
                "The AI models work in 8-bit, so a higher bit depth would not add any real color detail.").c_str());
    }

    // ---- two rows right of "Output depth bits", two columns (labels 476-571, controls 575-654), each centred:
    //        Language:      [ English      v ]
    //      VERSION: 1.0     [Reset to Default]
    CText(L2("IDC_STATIC_LANGUAGE", "Language:"), 476, 59, 95, 14);
    {
        std::vector<std::string> items;
        for (const auto& l : lang.GetLangList()) items.push_back(l.LangName);
        if (Combo("##lang", &comboLang, items, 575, 59, 79)) LangChange();
    }
    CText("VERSION: " APP_VERSION_NUM, 476, 75, 95, 14);
    if (Button(L("IDC_BUTTON_CLEAR_OUTPUT_DIR"), "clearout", 575, 75, 79, 14, !running)) resetConfirmRequest = true;

    // ---- Image Quality & Processing Settings (with Split size / Thread(s))
    GroupBox(L("IDC_STATIC_QUALITY_PROCESS_SETTING"), 7, 97, 572, 94);

    const ModelEntry* cm = CurrentModel();
    const bool isEsrgan = cm && cm->engine == EngineRealESRGAN;
    const bool isCugan = cm && cm->engine == EngineRealCUGAN;
    const bool canDenoise = !cm || cm->AnyDenoise();
    const bool canMagnify = !cm || cm->CanMagnify();
    // the selected model's name for tooltips ("NMKD Siax"): the list title before " - ", or the folder of a custom model
    std::string modelName;
    if (cm)
    {
        modelName = cm->folder;
        for (const auto& b : g_builtinModels)
            if (cm->langKey == b.langKey) modelName = L2(b.langKey, b.fallbackTitle);
        modelName = modelName.substr(0, modelName.find(" - "));
    }

    // models that allow a single mode: that option is locked (drawn normally, always selected) and every option says why
    //   built-in cleanup (Real-ESRGAN x4plus, NMKD, Nomos8kSC ...): the cleanup cannot be turned off -> Scale only
    //   no denoise network (Real-CUGAN NoSE)                                                          -> Scale only
    //   no scale network (custom models)                                                              -> Denoise only
    const bool builtIn = cm && cm->BuiltInCleanup();
    const bool scaleOnly = cm && canMagnify && (builtIn || !canDenoise);
    const bool denoiseOnly = cm && !canMagnify && canDenoise;
    std::string onlyTip;
    if (builtIn && canMagnify) onlyTip = Format(T("%s only works with AI Scale Only: its noise removal is built in and always on.").c_str(), modelName.c_str());
    else if (scaleOnly) onlyTip = Format(T("%s only works with AI Scale Only: it has no noise removal.").c_str(), modelName.c_str());
    else if (denoiseOnly) onlyTip = Format(T("%s only works with AI Denoise Only: it cannot enlarge pictures.").c_str(), modelName.c_str());
    auto onlyModeTip = [&]() {
        if (!onlyTip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) TooltipText("%s", onlyTip.c_str());
    };
    GroupBox(L("IDC_STATIC_TRANS_MODE"), 13, 108, 121, 76);
    bool modeChanged = false;
    // Non-AI Scale selected: the AI options are not locked to the model (it is not used)
    const bool wasNonAI = radioMode == 3;
    modeChanged |= Radio(L("IDC_RADIO_MODE_NOISE_SCALE"), "m0", &radioMode, 0, 21, 121, canDenoise && canMagnify && !builtIn);
    onlyModeTip();
    modeChanged |= Radio(L("IDC_RADIO_MODE_SCALE"), "m1", &radioMode, 1, 21, 137, canMagnify, 0, scaleOnly && !wasNonAI);
    onlyModeTip();
    modeChanged |= Radio(L("IDC_RADIO_MODE_NOISE"), "m2", &radioMode, 2, 21, 153, canDenoise && !builtIn, 0, denoiseOnly && !wasNonAI);
    if (!onlyTip.empty()) onlyModeTip();
    else if (isEsrgan && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        TooltipText("%s", Format(L2("TipModelDenoiseOnly", "%s: to clean the picture, the model enlarges it and then shrinks it back to its original size").c_str(), modelName.c_str()).c_str());
    modeChanged |= Radio(L2("IDC_RADIO_MODE_NON_AI", "Non-AI Scale"), "m3", &radioMode, 3, 21, 169, true);
    if (ImGui::IsItemHovered())
        TooltipText("%s", T("A classic resize with the filter you choose, without AI: fast and true to the original, nothing is added.\n"
            "Good for pixel art (Nearest Neighbor), quick resizes and making pictures smaller.").c_str());

    if (modeChanged)
    {
        if (wasNonAI && radioMode != 3) FixModeForModel(); // back to the AI: the model's own limits again
        OnModeChange();
    }

    const bool nonAI = radioMode == 3;
    const bool isNoise = radioMode == 0 || radioMode == 2;
    const bool isScale = radioMode != 2;
    const NonAiFilterInfo& nf = g_nonAiFilters[std::min(NonAiFilterCount - 1, std::max(0, nonAiFilter))];
    const std::string nfTitle = T(nf.title);

    if (nonAI)
    {
        // Non-AI Scale: the taps of Lanczos (2 / 3 / 4 / 8) and Jinc (3 / 4 / 8) in place of the denoise level
        GroupBox(T("Taps"), 139, 109, 65, 75);
        static const int tapValues[4] = {2, 3, 4, 8};
        int* taps = nf.taps == 1 ? &lanczosTaps : nf.taps == 2 ? &jincTaps : nullptr;
        int sel = -1;
        for (int k = 0; k < 4; k++) if (taps && *taps == tapValues[k]) sel = k;
        static const char* ids[4] = {"t0", "t1", "t2", "t3"};
        for (int k = 0; k < 4; k++)
        {
            const bool en = taps && !(nf.taps == 2 && k == 0);
            if (Radio(Format(T("%d-tap").c_str(), tapValues[k]), ids[k], &sel, k, 148, 121.f + 16.f * k, en) && taps)
            {
                *taps = tapValues[sel];
                ReplaceAddString();
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                if (!taps)
                    TooltipText("%s", Format(T("%s has no taps setting.").c_str(), nfTitle.c_str()).c_str());
                else if (nf.taps == 2 && k == 0)
                    TooltipText("%s", T("Jinc has no 2-tap version.").c_str());
                else if (nf.taps == 1)
                    TooltipText("%s", T("Lanczos: how many neighbouring pixels it looks at on each side. More taps = sharper, but more halos (thin light or dark outlines along edges).\n"
                        "2-tap: soft, 3-tap: the usual choice, 4-tap: sharper, 8-tap: the sharpest, with the most halos.").c_str());
                else
                    TooltipText("%s", T("Jinc: how far around each pixel it looks. More taps = sharper, but more halos and slower.\n"
                        "3-tap: the usual choice, 4-tap: sharper, 8-tap: the sharpest and much slower.").c_str());
            }
        }
    }
    else
    {
    // models with detail levels (NMKD Siax): "Detail level" with its own four options, in every mode
    const bool detailLevels = cm && cm->HasDetailLevels();
    GroupBox(detailLevels ? T("Detail level") : L("IDC_STATIC_JPEG_NOISE_LEVEL"), 139, 109, 65, 75);
    bool noiseChanged = false;
    for (int lv = 0; lv < 4; lv++)
    {
        static const char* keys[4] = {"IDC_RADIONOISE_LEVEL0", "IDC_RADIONOISE_LEVEL1", "IDC_RADIONOISE_LEVEL2", "IDC_RADIONOISE_LEVEL3"};
        const std::string detailName = lv == 0 ? T("Faithful") : lv == 1 ? T("Balanced") : lv == 2 ? T("Detailed") : T("Maximum");
        static const char* ids[4] = {"n0", "n1", "n2", "n3"};
        const bool esrLevels = isEsrgan && cm->NoiseLevelAvailable(0);
        const bool en = detailLevels || (isNoise && (!isEsrgan || esrLevels) && (!cm || cm->NoiseLevelAvailable(lv)));
        noiseChanged |= Radio(detailLevels ? detailName : L(keys[lv]), ids[lv], &radioNoise, lv, 148, 121.f + 16.f * lv, en);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            if (detailLevels)
                TooltipText("%s", Format(T("%s: the detail level mixes it with a softer version of the same model. Lower = softer and closer to the original, higher = more detail.\n"
                    "Faithful = 40 %%, Balanced = 60 %%, Detailed = 80 %%, Maximum = 100 %% (only %s). Works in every mode").c_str(),
                    modelName.c_str(), modelName.c_str()).c_str());
            else if (esrLevels && cm->type == "lsdir-compact")
                TooltipText("%s", T("LSDIR Compact: the level sets how much it cleans up\n"
                    "Level 0 = JPEG blocks only, Level 1-2 = more, Level 3 = also blur and noise (AI Scale Only = no cleanup, the most detail)").c_str());
            else if (esrLevels)
                TooltipText("%s", T("Real-ESRGAN General: the level sets how strongly it removes noise\n"
                    "Level 0 = 25 %, Level 1 = 50 %, Level 2 = 75 %, Level 3 = 100 % (AI Scale Only = the weakest)").c_str());
            else if (isEsrgan)
                TooltipText("%s", Format(L2("TipModelNoNoise", "%s removes noise, JPEG blocks and blur on its own; there is no level to set").c_str(), modelName.c_str()).c_str());
            else if (cm && !canDenoise)
                TooltipText("%s", Format(T("%s only works with AI Scale Only: it has no noise removal.").c_str(), modelName.c_str()).c_str());
            else if (isCugan && lv == 0)
                TooltipText("%s", L2("TipCuganLevel0", "Real-CUGAN: Level 0 = conservative: it removes the least and keeps the most original detail").c_str());
            else if (lv == 0)
                TooltipText("%s", L2("TipLevel0", "Level 0 is the lightest noise removal: on clean pictures you will hardly see a difference.\n"
                    "Use Level 1-3 for visible noise or JPEG blocks.").c_str());
            else if (cm && !cm->NoiseLevelAvailable(lv))
                TooltipText("%s", L2("TipLevelMissing", "this model has no version for this denoise level").c_str());
        }
    }
    if (noiseChanged) ReplaceAddString();
    }

    GroupBox(L("IDC_STATIC_SCALE_RATE"), 209, 109, 155, 75);
    bool scaleChanged = false;
    scaleChanged |= Radio(L("IDC_RADIO_SCALE_RATIO"), "s0", &radioScale, 0, 213, 121, isScale, 309);
    scaleChanged |= Radio(L("IDC_RADIO_SCALE_WIDTH"), "s1", &radioScale, 1, 213, 137, isScale, 309);
    scaleChanged |= Radio(L("IDC_RADIO_SCALE_HEIGHT"), "s2", &radioScale, 2, 213, 153, isScale, 309);
    scaleChanged |= Radio(L("IDC_RADIO_SCALE_WIDTH_HEIGHT"), "s3", &radioScale, 3, 213, 169, isScale, 309);
    if (scaleChanged) ScaleRadio();
    {
        // rate: digits and one point, at most 2 decimals; anything else is blocked with a warning
        At(311, 119, 14);
        ImGui::SetNextItemWidth(W(49));
        ImGui::BeginDisabled(!(isScale && radioScale == 0));
        CenterText cts(editScaleRatio, W(49));
        if (ImGui::InputText("##sratio", editScaleRatio, sizeof(editScaleRatio),
                ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackEdit, &DialogEvent::ScaleRatioCallback, this))
            ReplaceAddString();
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered())
            TooltipText("%s", L2("TipScaleRate", "numbers only, up to 2 decimals (e.g. 1.5, 2.25)").c_str());
        if (scaleRateWarn)
        {
            scaleRateWarn = false;
            ShowScaleRateWarning();
        }
    }
    {
        // <Width> / <Height>: digits only, anything else is blocked with a warning
        const char* ids[2] = {"##swidth", "##sheight"};
        char* bufs[2] = {editScaleWidth, editScaleHeight};
        const size_t sizes[2] = {sizeof(editScaleWidth), sizeof(editScaleHeight)};
        for (int k = 0; k < 2; k++)
        {
            At(311, k == 0 ? 135.f : 151.f, 14);
            ImGui::SetNextItemWidth(W(49));
            ImGui::BeginDisabled(!(isScale && (radioScale == k + 1 || radioScale == 3))); // <Width>x<Height> uses both
            CenterText ctw(bufs[k], W(49));
            if (ImGui::InputText(ids[k], bufs[k], sizes[k], ImGuiInputTextFlags_CallbackCharFilter, &DialogEvent::DigitsOnlyCallback, this))
                ReplaceAddString();
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                TooltipText("%s", L2("TipScaleNum", "whole numbers only (0-9), in pixels").c_str());
        }
        if (scaleNumWarn)
        {
            scaleNumWarn = false;
            ShowScaleNumWarning();
        }
    }
    {
        // <Width>x<Height> has no boxes of its own: it takes the Width and Height boxes above
        // two small lines, centred in the place of a box (x 311, width 49) on the row (y 167, height 14)
        const bool active = isScale && radioScale == 3;
        const std::vector<std::string> lines = Split(T("Enter your\nvalues above"), '\n', false);
        const float fs = ImGui::GetFontSize() * 0.8f, lh = fs * 1.05f;
        const ImVec2 o = ImGui::GetWindowPos(), p = P(311, 167);
        float y = o.y + p.y + (H(14) - lh * lines.size()) * 0.5f;
        for (const auto& line : lines)
        {
            const float tw = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, line.c_str()).x;
            ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), fs, ImVec2(o.x + p.x + (W(49) - tw) * 0.5f, y),
                ImGui::GetColorU32(active ? ImGuiCol_Text : ImGuiCol_TextDisabled), line.c_str());
            y += lh;
        }
        if (HoverRect(311, 167, 51, 14))
            TooltipText("%s", T("Enter your desired <Width> and <Height> values in two text fields above.").c_str());
    }

    if (nonAI)
    {
        // Non-AI Scale: the filter in place of the model
        GroupBox(T("Filter"), 368, 109, 130, 37);
        std::vector<std::string> items, tips;
        for (const auto& fi : g_nonAiFilters) { items.push_back(T(fi.title)); tips.push_back(T(fi.tip)); }
        g_nextListMinW = W(130);
        if (Combo("##filter", &nonAiFilter, items, 372, 123, 110, true, nullptr, nullptr, &tips)) ReplaceAddString();
        if (ImGui::IsItemHovered() && !ImGui::IsPopupOpen("##filter"))
            TooltipText("%s", (nfTitle + "\n" + T(nf.tip)).c_str());
        if (HelpButton("filterhelp", 483, 123, 13)) filterHelpRequest = true;
        if (ImGui::IsItemHovered())
            TooltipText("%s", T("Which filter for which picture? Every filter explained").c_str());
    }
    else
    {
    GroupBox(L("IDC_STATIC_MODEL"), 368, 109, 130, 37);
    {
        std::vector<std::string> items;
        for (const auto& m : models)
        {
            std::string t;
            if (!m.langKey.empty())
            {
                const BuiltinModel* b = nullptr;
                for (const auto& bm : g_builtinModels) if (m.langKey == bm.langKey) b = &bm;
                t = L2(m.langKey.c_str(), b ? b->fallbackTitle : m.folder.c_str());
            }
            else
                t = m.folder;
            items.push_back(t);
        }
        if (items.empty()) items.push_back(T("(no models-* folder)"));
        // the list entries are longer than the box: let the popup grow
        // and at most 10 rows high: more models scroll (the selected one is scrolled into view)
        g_nextListMinW = W(215);
        g_nextListRows = 10;
        // the closed box shows the model name only ("Real-CUGAN SE"), the list shows name - description
        std::string shortName;
        if (comboModel >= 0 && comboModel < (int)items.size())
            shortName = items[comboModel].substr(0, items[comboModel].find(" - "));
        if (Combo("##model", &comboModel, items, 372, 123, 110, true, &shortName)) OnModelChange();
        if (comboModel >= 0 && comboModel < (int)items.size() && ImGui::IsItemHovered())
            TooltipText("%s", items[comboModel].c_str());
        if (HelpButton("modelhelp", 483, 123, 13)) modelHelpRequest = true;
        if (ImGui::IsItemHovered())
            TooltipText("%s", L2("TipModelHelp", "Which model for which picture? Every model explained").c_str());
    }
    }

    // ncnn: device selection (vulkan gpu / cpu) right on the main window
    GroupBox(L2("IDC_STATIC_DEVICE", "Processing Unit"), 368, 147, 130, 37);
    {
        int idx = DeviceComboIndex();
        std::vector<std::string> items = DeviceComboItems();
        std::vector<std::string> shortItems = items; // "GPU 0" when the name does not fit
        for (size_t i = 0; i < gpus.size(); i++) shortItems[i + 1] = Format("GPU %d", gpus[i].index);
        if (gpuState == 1)
        {
            items[0] += " - " + L2("MessageDetecting", "Detecting...");
            shortItems[0] = L2("MessageDetecting", "Detecting...");
        }
        if (Combo("##device", &idx, items, 372, 161, 122, true, nullptr, &shortItems)) SetDeviceFromCombo(idx);
        if (!ImGui::IsPopupOpen("##device") && (ImGui::IsItemHovered() || HoverRect(368, 147, 130, 37)))
            TooltipText("%s", L2("TipProcessingUnit", "Which part of the computer does the work.\n"
                "GPU (graphics card): fast. Works with NVIDIA, AMD and Intel cards that support Vulkan; no CUDA needed.\n"
                "CPU (processor): much slower, but works on any computer.\n"
                "Auto: the GPU, or the CPU if no suitable graphics card is found.").c_str());
    }

    // ---- Split size / Thread(s): two equal boxes right of Model / Device, the same height, controls centred in them

    if (nonAI)
    {
        // Non-AI Scale: Anti-Ringing in place of the split size (the filters need none). A filter without halos shows
        // Off, greyed out; the choice is kept and comes back with a filter that has halos
        GroupBox(T("Anti-Ringing"), 503, 109, 72, 37);
        std::vector<std::string> items = {T("Off"), T("Relaxed"), T("Strict (Soft)")};
        // the closed box: the short form when the full name does not fit (the list shows the full names)
        const std::vector<std::string> shortItems = {T("Off"), T("Relaxed"), T("Strict")};
        int shown = nf.rings ? std::min(2, std::max(0, nonAiAR)) : 0;
        g_nextListMinW = W(80);
        if (Combo("##antiring", &shown, items, 507, 123, 64, nf.rings, nullptr, &shortItems) && nf.rings)
        {
            nonAiAR = shown;
            ReplaceAddString();
        }
        if (HoverRect(503, 109, 72, 37) && !ImGui::IsPopupOpen("##antiring"))
        {
            std::string tip = T("Removes the halos (thin light or dark outlines) that sharp filters leave along hard edges.");
            if (!nf.rings && nonAiFilter == DefaultNonAiFilter)
                tip += "\n" + T("Not available with Bicubic Mitchell: it creates almost no halos, so there is nothing to remove.");
            else if (!nf.rings)
                tip += "\n" + Format(T("Not available with %s: it creates no halos, so there is nothing to remove.").c_str(), nfTitle.c_str());
            else
                tip += "\n" + T("Off: no change. Relaxed: removes most halos and keeps the picture sharp. "
                    "Strict (Soft): removes all halos, but the picture becomes a little softer.");
            TooltipText("%s", tip.c_str());
        }
    }
    else
    {
    GroupBox(L("IDC_STATIC_CROP_SIZE"), 503, 109, 72, 37);
    // the list, setting.ini and Reset to Default also change the text: a valid one is the value an edit falls back to
    if (IsIntTextIn(comboCrop, 0, MaxSplitSize)) splitLastValid = comboCrop;
    EditCombo("##crop", comboCrop, sizeof(comboCrop), cropItems, 507, 123, 46, true, &DialogEvent::SplitSizeCallback, this);
    if (splitWarn) { splitWarn = false; ShowOnceWarning(SplitSizeRangeText()); }
    if (HoverRect(503, 109, 50, 37))
        TooltipText("%s", L2("TipCropSize", "Acceptable value: From 0 to 512.\n"
            "The AI cuts big pictures into square pieces of this size, so they fit in the graphics card's memory.\n"
            "0 = automatic, based on the free graphics memory (recommended).\n"
            "1 = no split: the whole picture in one piece.\n"
            "Bigger = a little faster but needs more memory. Click ? for details.").c_str());
    if (HelpButton("crophelp", 556, 123, 15)) speedHelpRequest = true;
    if (ImGui::IsItemHovered()) TooltipText("%s", L2("TipSpeedHelp", "What do Split size and Thread(s) do?").c_str());
    }

    GroupBox(L2("IDC_STATIC_PROC_THREADS", "Thread(s)"), 503, 147, 72, 37);
    {
        std::vector<std::string> items;
        for (int i = 1; i <= MaxBatchSizeList; i++) items.push_back(std::to_string(i));
        // heavy models: greyed out and shown as 1 (the user's value is kept for the other models)
        const bool heavy = cm && cm->heavy && !nonAI;
        char one[4] = "1";
        if (heavy) EditCombo("##batch", one, sizeof(one), items, 507, 161, 46, false);
        else
        {
            if (IsIntTextIn(comboBatch, 1, MaxBatchSizeList)) threadsLastValid = comboBatch;
            EditCombo("##batch", comboBatch, sizeof(comboBatch), items, 507, 161, 46, true, &DialogEvent::ThreadsCallback, this);
            if (threadsWarn) { threadsWarn = false; ShowOnceWarning(ThreadsRangeText()); }
        }
        if (heavy && HoverRect(503, 147, 50, 37))
            TooltipText("%s", Format(T("Thread(s) is locked at 1 for heavy models like %s:\n"
                "the graphics card converts one picture at a time, so it does not run out of memory").c_str(), modelName.c_str()).c_str());
        else if (HoverRect(503, 147, 50, 37))
            TooltipText("%s", L2("TipThreads", "Acceptable value: From 1 to 20.\n"
                "GPU: how many pictures are converted at the same time (helps with folders and many files).\n"
                "CPU: how many processor cores are used.\n"
                "Default 2. Click ? for details.").c_str());
        if (HelpButton("threadhelp", 556, 161, 15)) speedHelpRequest = true;
        if (ImGui::IsItemHovered()) TooltipText("%s", L2("TipSpeedHelp", "What do Split size and Thread(s) do?").c_str());
    }

    // one column centred between the quality box (right edge 579) and the window edge (658),
    // from the top of "Split size" to the bottom of "Thread(s)" with equal gaps
    if (Button(L("IDC_BUTTON_APP_SETTING"), "appset", 588.5f, 109, 60, 14)) AppSetting();
    if (Button(L2("IDC_BUTTON_CHECK_GPU", "Re-Detect GPU"), "checkgpu", 588.5f, 129.33f, 60, 14, !running)) CheckGPU();
    if (Button(L("IDC_BUTTON_EXEC"), "exec", 588.5f, 149.67f, 60, 14, !running)) Exec();
    if (Button(L("IDC_BUTTON_CANCEL"), "cancel", 588.5f, 170, 60, 14, running && !cancelFlag)) Cancel();

    // ---- progress
    {
        ImGui::SetCursorPos(P(7, 196));
        float frac = progressMax > 0 ? (float)progressNow / (float)progressMax : 0.0f;
        // animated file in progress: move within the current file by frames
        if (running && progressMax > 0 && frameTotal > 0)
            frac = std::min(1.0f, (progressNow + (float)frameNow / (float)frameTotal) / (float)progressMax);
        std::string overlay;
        if (running)
        {
            overlay = Format("%d / %d", progressNow, progressMax);
            if (frameTotal > 0)
                overlay += Format("   %s %d/%d", L2("MessageFrame", "frame").c_str(), frameNow, frameTotal);
            // time left, estimated from the second file on like caffe
            if (progressNow >= 2 && progressMax > progressNow)
            {
                const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - firstDoneTime).count();
                const double avg = el / (progressNow - 1);
                const long long left = (long long)ceil(avg * (progressMax - progressNow));
                overlay += Format("   %s: %02lld:%02lld:%02lld", L("MessageTimeLeft").c_str(), left / 3600, (left / 60) % 60, left % 60);
            }
            else if (progressMax != progressNow)
                overlay += "   " + L("MessageTimeLeftUnknown");
        }
        ImGui::ProgressBar(frac, ImVec2(W(651), H(14)), overlay.empty() ? "" : overlay.c_str());
    }

    // ---- log
    {
        ImGui::SetCursorPos(P(7, 214));
        ImGui::BeginChild("##log", ImVec2(W(651), H(logHeightDlu)), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        static size_t lastLen = 0;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
        ImGui::TextUnformatted(logMessage.c_str());
        ImGui::PopStyleVar();
        if (logMessage.size() != lastLen)
        {
            ImGui::SetScrollHereY(1.0f);
            lastLen = logMessage.size();
        }
        if (ImGui::BeginPopupContextWindow("##logctx"))
        {
            if (ImGui::MenuItem(T("Copy").c_str())) ImGui::SetClipboardText(logMessage.c_str());
            if (ImGui::MenuItem(T("Clear").c_str())) logMessage.clear();
            ImGui::EndPopup();
        }
        ImGui::EndChild();
    }
    (void)s;
}

// the share of free VRAM / RAM: 2 digits, 20-80
static bool PercentValid(const char* t)
{
    if (strlen(t) != 2 || t[0] < '0' || t[0] > '9' || t[1] < '0' || t[1] > '9') return false;
    const int v = atoi(t);
    return v >= 20 && v <= 80;
}

// what may be typed on the way to 20-80: empty, a first digit 2-8, then 20-80
static bool PercentTyping(const std::string& t)
{
    if (t.empty()) return true;
    if (t.size() == 1) return t[0] >= '2' && t[0] <= '8';
    return PercentValid(t.c_str());
}

int DialogEvent::PercentCallback(ImGuiInputTextCallbackData* data)
{
    DialogEvent* self = (DialogEvent*)data->UserData;
    std::string& last = data->Buf == self->app.vramText ? self->app.vramLast : self->app.ramLast;
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
    {
        if (data->EventChar >= '0' && data->EventChar <= '9') return 0;
        self->percentWarn = true;
        return 1;
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
    {
        const std::string t(data->Buf, data->BufTextLen);
        if (PercentTyping(t))
            last = t;
        else
        {
            // e.g. 1, 9, 15, 85: undone right away, with the warning
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, last.c_str());
            data->CursorPos = data->BufTextLen;
            data->SelectionStart = data->SelectionEnd = data->CursorPos;
            self->percentWarn = true;
        }
    }
    return 0;
}

void DialogEvent::ShowPercentWarning()
{
    const std::string text = T("Only 1 valid value between 20 and 80 (percentage) is accepted.");
    for (const auto& m : msgBoxes)
        if (m.text == text) return;
    MessageBox(text, L("MessageTitleError"), IconWarning);
}

// total and free RAM in MB (the App Setting window shows them, refreshed once a second)
static void SystemRam(uint64_t& totalMB, uint64_t& freeMB)
{
    static uint64_t t = 0, f = 0;
    static std::chrono::steady_clock::time_point last;
    const auto now = std::chrono::steady_clock::now();
    if (t == 0 || now - last > std::chrono::seconds(1))
    {
        last = now;
#ifdef _WIN32
        MEMORYSTATUSEX ms;
        ms.dwLength = sizeof(ms);
        if (GlobalMemoryStatusEx(&ms)) { t = ms.ullTotalPhys >> 20; f = ms.ullAvailPhys >> 20; }
#else
        if (FILE* fp = fopen("/proc/meminfo", "r"))
        {
            char line[256];
            unsigned long long kb;
            while (fgets(line, sizeof(line), fp))
            {
                if (sscanf(line, "MemTotal: %llu kB", &kb) == 1) t = kb >> 10;
                else if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1) f = kb >> 10;
            }
            fclose(fp);
        }
#endif
    }
    totalMB = t;
    freeMB = f;
}

void DialogEvent::DrawAppSetting(float s)
{
    // a percentage field (2 digits, 20-80) with "%" after it; typing is checked like Output quality
    auto PercentField = [this](const char* id, char* buf, float x, float y) {
        At(x, y, 14);
        ImGui::SetNextItemWidth(W(26));
        {
            CenterText ct(buf, W(26));
            ImGui::InputText(id, buf, 3, ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackEdit, &DialogEvent::PercentCallback, this);
        }
        RowLabel("%", x + 29, y, x + 40);
    };
    // drawn inside its own os window (DrawModal); child with the dialog-unit coordinate system of IDD_DIALOG_APP_SETTING
    ImGui::BeginChild("##appsetbody", ImVec2(W(309), H(431)), 0, ImGuiWindowFlags_NoScrollbar);


    // rows of 14 with a gap of 5; label column 7-75 (vertically centred on the field), fields from 77

    // Input and Output Settings: no overwrite, then the custom folders (off by default = the main window's paths;
    // on with a field left empty = the main window's path for that one), greyed out and without hover while off
    GroupBox(T("Input and Output Settings"), 7, 258, 295, 84);
    Check(L("IDC_CHECK_OUTPUT_NO_OVERWRITE"), "noow", &app.noOverwrite, 14, 273, true, 298);
    if (ImGui::IsItemHovered() || HoverRect(14, 273, 284, 10))
        TooltipText("%s", L2("TipNoOverwrite", "Checked: a picture whose output file already exists is skipped - it is not converted again and the existing\n"
        "file is kept. The log lists every skipped picture. Handy to resume a folder conversion that was stopped.\n"
        "Unchecked (default): existing output files are replaced.").c_str());
    Check(T("Enable custom Input and Output folder paths"), "customdirs", &app.customDirs, 14, 287, true, 298);
    ImGui::BeginDisabled(!app.customDirs);
    RowLabel(L("IDC_STATIC_INPUT_DIR_FIX"), 14, 303, 77);
    Edit("##indirfix", app.inputDirFix, sizeof(app.inputDirFix), 79, 303, 195, 14);
    if (InlineButton("...", "indirfixbtn", 278, 303, 20))
    {
        StartPicker(3, true, L("IDC_STATIC_INPUT_DIR_FIX"), app.inputDirFix);
    }
    RowLabel(L("IDC_STATIC_OUTPUT_DIR_FIX"), 14, 322, 77);
    Edit("##outdirfix", app.outputDirFix, sizeof(app.outputDirFix), 79, 322, 195, 14);
    if (InlineButton("...", "outdirfixbtn", 278, 322, 20))
    {
        StartPicker(4, true, L("IDC_STATIC_OUTPUT_DIR_FIX"), app.outputDirFix);
    }
    ImGui::EndDisabled();

    // Performance: the memory limits (reading / saving threads are fixed: 1 / 2)
    // Models Settings: options of one engine each, in a small box per engine
    GroupBox(L2("IDC_STATIC_MODEL_SETTINGS", "Models Settings"), 7, 7, 295, 169);
    GroupBox("Real-CUGAN", 14, 20, 281, 30);
    RowLabel(L2("IDC_STATIC_SYNCGAP", "Sync gap"), 21, 32, 115);
    {
        std::vector<std::string> items = {
            L2("SyncGap0", "0 - off (fastest, tiles may differ in tone)"),
            L2("SyncGap1", "1 - accurate (slowest)"),
            L2("SyncGap2", "2 - rough"),
            L2("SyncGap3", "3 - very rough (default)")};
        Combo("##syncgap", &app.syncgap, items, 120, 32, 168);
        if (ImGui::IsItemHovered() || HoverRect(21, 32, 94, 14))
            TooltipText("%s", L2("TipSyncGap", "Real-CUGAN only. Big pictures are converted in pieces (see Split size). Without this, pieces next to each other can come out in slightly different tones (faint squares, e.g. in a sky). Sync gap makes all pieces use the same colour reference:\n"
                "0 - off: fastest, pieces may differ.\n"
                "1 - accurate: the best match, the slowest.\n"
                "2 - rough: faster.\n"
                "3 - very rough (default): fast and already seamless - keep this.").c_str());
    }

    // Post-AI Conversion Settings: the AI result is resized to the exact output size (e.g. 2.25x, Width x Height)
    const std::string linearTip = T("Makes pictures smaller in linear light: the brightness stays right, so thin bright lines and dots do not turn darker.\n"
        "Only used when the picture gets smaller (no side gets bigger). When enlarging it would make halos stronger, so it is skipped. Default: off.");
    const std::string arTipHead = T("Removes the halos (thin light or dark outlines) that sharp filters leave along hard edges.");
    const std::vector<std::string> arItems = {T("Off"), T("Relaxed"), T("Strict (Soft)")};
    // Color Debanding and Dithering: the same lists and tooltips in both boxes
    const std::vector<std::string> debandItems = {T("Off"), T("Low"), T("Medium"), T("High")};
    const std::vector<std::string> debandTips = {
        T("No change."),
        T("Smooths narrow bands (up to about 16 pixels wide). The safest choice."),
        T("Also smooths wider bands (up to about 50 pixels wide)."),
        T("Also smooths very wide bands (up to about 130 pixels wide), e.g. a big sky. Can soften very faint shading.")};
    const std::string debandTip = T("Smooths away colour banding: visible steps instead of a smooth fade, in skies, shadows and soft gradients\n"
        "(common in game art, old 3D renders and heavily compressed JPGs). Only flat areas change; edges, lines and texture stay as they are.\n"
        "Low: narrow bands, Medium: wider bands, High: also very wide bands. Default: Off.");
    const std::vector<std::string> ditherItems = {T("Off"), T("Ordered"), T("Error Diffusion")};
    const std::vector<std::string> ditherTips = {
        T("No dithering: no grain, but smooth gradients can show visible steps."),
        T("A fine, regular dot pattern: even grain."),
        T("Spreads the tiny colour differences over the next pixels: the smoothest, most natural-looking result.")};
    const std::string ditherTip = T("Saved pictures have 256 levels per colour, so a very smooth fade can turn into visible steps when a picture is resized.\n"
        "Dithering hides those steps with a very fine grain, so gradients stay smooth. Only used when the picture is resized;\n"
        "it cannot remove steps that are already in the picture (Color Debanding does that). Default: Off.");
    // the 3 phases, under every Pre-AI / Post-AI Conversion tooltip
    const std::string phasesTip = T("Every picture goes through 3 phases before it is saved:\n"
        "1. Pre-AI Conversion: the original picture is prepared for the AI.\n"
        "2. AI Conversion: the AI model enlarges and/or cleans up the picture. It can only enlarge in whole steps (2x, 3x or 4x).\n"
        "3. Post-AI Conversion: the AI result is shrunk to the exact size you asked for (for example 2.25x, or a Width x Height).\n"
        "This phase is skipped when you ask for exactly 2x, 3x or 4x.");

    GroupBox(T("Pre-AI Conversion Settings"), 14, 54, 281, 30);
    RowLabel(T("Color Debanding"), 21, 66, 115);
    Combo("##predeband", &app.preDeband, debandItems, 120, 66, 168, true, nullptr, nullptr, &debandTips);
    if (HoverRect(21, 66, 267, 14) && !ImGui::IsPopupOpen("##predeband"))
        TooltipText("%s", (debandTip + "\n\n" + T("Here it runs in Pre-AI Conversion, so the bands are already smooth before AI Conversion.\n"
            "If they were left in, the AI would sharpen them and make them stand out even more.") + "\n\n" + phasesTip).c_str());

    GroupBox(T("Post-AI Conversion Settings"), 14, 88, 281, 82);
    {
        const std::string boxTip = T("These settings choose how Post-AI Conversion shrinks the picture to your exact size:\n"
            "the resampling filter, its anti-ringing, dithering and linear light.\n"
            "For 2.25x, for example, AI Conversion makes 4x and Post-AI Conversion shrinks it to 2.25x.") + "\n\n" + phasesTip;
        RowLabel(T("Non-AI Downscaling Filter"), 21, 100, 115);
        if (HoverRect(21, 100, 94, 14)) TooltipText("%s", boxTip.c_str());
        std::vector<std::string> items, tips;
        for (const auto& pf : g_postFilters) { items.push_back(T(pf.title)); tips.push_back(T(pf.tip)); }
        Combo("##postfilter", &app.postFilter, items, 120, 100, 168, true, nullptr, nullptr, &tips);
        const PostFilterInfo& pf = g_postFilters[std::min(PostFilterCount - 1, std::max(0, app.postFilter))];
        if (ImGui::IsItemHovered() && !ImGui::IsPopupOpen("##postfilter"))
            TooltipText("%s", (T(pf.title) + "\n" + T(pf.tip)).c_str());

        RowLabel(T("Anti-Ringing Filter"), 21, 118, 115);
        int shown = pf.rings ? std::min(2, std::max(0, app.postAR)) : 0;
        if (Combo("##postar", &shown, arItems, 120, 118, 168, pf.rings) && pf.rings) app.postAR = shown;
        if (HoverRect(21, 118, 267, 14) && !ImGui::IsPopupOpen("##postar"))
            TooltipText("%s", (arTipHead + "\n" + (pf.rings
                ? T("Off: no change. Relaxed: removes most halos and keeps the picture sharp. "
                    "Strict (Soft): removes all halos, but the picture becomes a little softer.")
                : T("Not available with Bicubic Mitchell: it creates almost no halos, so there is nothing to remove.")) + "\n\n"
                + T("Used in Post-AI Conversion, together with the resampling filter.") + "\n\n" + phasesTip).c_str());

        RowLabel(T("Dithering"), 21, 136, 115);
        Combo("##postdither", &app.postDither, ditherItems, 120, 136, 168, true, nullptr, nullptr, &ditherTips);
        if (HoverRect(21, 136, 267, 14) && !ImGui::IsPopupOpen("##postdither"))
            TooltipText("%s", (ditherTip + "\n\n" + T("Used in Post-AI Conversion, when the AI result is shrunk to your exact size.")
                + "\n\n" + phasesTip).c_str());

        Check(T("Scale in linear light (Downscaling Only)"), "postlinear", &app.postLinear, 21, 154, true, 290);
        if (ImGui::IsItemHovered() || HoverRect(21, 154, 267, 10))
            TooltipText("%s", (linearTip + "\n\n" + T("Used in Post-AI Conversion, when the AI result is shrunk to your exact size\n"
                "(for example, a 4x AI result shrunk to 2.25x).") + "\n\n" + phasesTip).c_str());
    }

    // Non-AI Filters Settings: the Non-AI Scale mode (its filter, taps and anti-ringing are in the main window)
    GroupBox(T("Non-AI Filters Settings"), 7, 184, 295, 66);
    RowLabel(T("Color Debanding"), 14, 198, 115);
    Combo("##nonaideband", &app.nonAiDeband, debandItems, 120, 198, 175, true, nullptr, nullptr, &debandTips);
    if (HoverRect(14, 198, 281, 14) && !ImGui::IsPopupOpen("##nonaideband"))
        TooltipText("%s", (debandTip + "\n\n" + T("The Non-AI Scale mode has no AI: the bands are smoothed first, then the picture is resized\n"
            "with the filter chosen in the main window. Smoothing first means the filter does not sharpen the bands.")).c_str());
    RowLabel(T("Dithering"), 14, 216, 115);
    Combo("##nonaidither", &app.nonAiDither, ditherItems, 120, 216, 175, true, nullptr, nullptr, &ditherTips);
    if (HoverRect(14, 216, 281, 14) && !ImGui::IsPopupOpen("##nonaidither"))
        TooltipText("%s", (ditherTip + "\n\n" + T("Used in the Non-AI Scale mode, when the picture is resized with the filter chosen in the main window.")).c_str());
    Check(T("Scale in linear light (Downscaling Only)"), "nonailinear", &app.nonAiLinear, 14, 234, true, 298);
    if (ImGui::IsItemHovered() || HoverRect(14, 234, 284, 10))
        TooltipText("%s", (linearTip + "\n\n" + T("Used in the Non-AI Scale mode, when the picture is resized with the filter chosen in the main window.")).c_str());

    GroupBox(L2("IDC_STATIC_NCNN_ADVANCED", "Performance"), 7, 352, 295, 52);

    // rows 1 / 2: memory, like Photoshop's Memory Usage: what there is, what is free, the share RePicturer may use
    // (a share of the FREE memory when a conversion starts, not of the total)
    {
        // the gpu chosen above (the first one for Auto)
        const GpuDevice* gd = nullptr;
        const int dev = DeviceComboIndex(); // the Processing Unit of the main window
        if (dev > 0 && dev <= (int)gpus.size()) gd = &gpus[dev - 1];
        else if (!gpus.empty()) gd = &gpus[0];
        std::string info;
        if (dev > (int)gpus.size()) info = T("VRAM: not used (CPU)");
        else if (gpuState == 1) info = T("VRAM: Detecting...");
        else if (!gd) info = T("VRAM: no GPU found");
        else if (gd->totalMB > 0) info = Format(T("VRAM: %d MB total, %d MB free").c_str(), gd->totalMB, gd->heapMB);
        else info = Format(T("VRAM: %d MB free").c_str(), gd->heapMB);
        RowLabel(info, 14, 366, 166);
        RightLabel(T("Let RePicturer use"), 168, 366, 252);
        PercentField("##vram", app.vramText, 255, 366);
        if (ImGui::IsItemHovered() || HoverRect(14, 366, 281, 14))
            TooltipText("%s", L2("TipVramLimit", "Acceptable value: From 20% to 80%.\nThe most GPU memory (VRAM) RePicturer may use, as a share of the memory that is free\n"
                "when a conversion starts - not of the whole card. Example: 16 GB card, 12 GB free, 60 % = 7.2 GB.\n"
                "20 - 60 % is a safe range: it leaves room for Windows, the browser and games, and avoids\n"
                "out-of-memory errors and crashes. Go above 60 % only when nothing else uses the GPU.\n"
                "An image that fails is retried up to 2 times: first in 2 tiles, then as 1 tile. Default 60 %.").c_str());
    }
    {
        uint64_t totalMB = 0, freeMB = 0;
        SystemRam(totalMB, freeMB);
        RowLabel(Format(T("RAM: %d MB total, %d MB free").c_str(), (int)totalMB, (int)freeMB), 14, 385, 166);
        RightLabel(T("Let RePicturer use"), 168, 385, 252);
        PercentField("##ram", app.ramText, 255, 385);
        if (ImGui::IsItemHovered() || HoverRect(14, 385, 281, 14))
            TooltipText("%s", L2("TipRamLimit", "Acceptable value: From 20% to 80%.\nThe most RAM the pictures in progress may use, as a share of the RAM that is free\n"
                "when a conversion starts - not of all RAM. Example: 32 GB RAM, 20 GB free, 60 % = 12 GB.\n"
                "20 - 60 % is a safe range: Windows and your other programs keep enough memory, and the PC\n"
                "does not slow down or freeze. Go above 60 % only when nothing else is running.\n"
                "When the limit is reached the next pictures wait; a single picture bigger than the limit fails. Default 60 %.").c_str());
    }


    if (percentWarn)
    {
        percentWarn = false;
        ShowPercentWarning();
    }

    bool ok = Button(L2("OK", "OK"), "appok", 198, 414, 50, 14);
    bool cancel = Button(L2("Cancel", "Cancel"), "appcancel", 252, 414, 50, 14);
    ImGui::EndChild();

    if (ok && (!PercentValid(app.vramText) || !PercentValid(app.ramText)))
    {
        ShowPercentWarning();
        ok = false;
        cancel = false; // stays open to correct it
    }
    else if (ok)
    {
        app.vramPercent = atoi(app.vramText);
        app.ramPercent = atoi(app.ramText);
        isOutputNoOverwrite = app.noOverwrite;
        tInputDirFix = app.inputDirFix;
        tOutputDirFix = app.outputDirFix;
        useCustomDirs = app.customDirs;
        syncgap = app.syncgap;
        postFilter = app.postFilter;
        postAR = app.postAR;
        postLinear = app.postLinear;
        nonAiLinear = app.nonAiLinear;
        preDeband = app.preDeband;
        postDither = app.postDither;
        nonAiDeband = app.nonAiDeband;
        nonAiDither = app.nonAiDither;
        vramPercent = app.vramPercent;
        ramPercent = app.ramPercent;
        if (useCustomDirs && !tOutputDirFix.empty() && PathExists(tOutputDirFix))
            output_dir = tOutputDirFix;
        SaveIni();
    }
    if (ok || cancel || ImGui::IsKeyPressed(ImGuiKey_Escape))
        appSettingOpen = false;
}

void DialogEvent::DrawMessageBoxes(float s)
{
    if (msgBoxes.empty()) return;
    // drawn inside its own os window (DrawModal), titled with m.title
    const MsgBox m = msgBoxes.front();
    ImGui::Dummy(ImVec2(280 * s, 0)); // minimum width
    const char* icon = m.icon == IconError ? "(x)" : m.icon == IconWarning ? "(!)" : "(i)";
    ImGui::TextUnformatted(icon);
    ImGui::SameLine();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 560 * s);
    ImGui::TextUnformatted(m.text.c_str());
    ImGui::PopTextWrapPos();
    const float right = std::max(ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x, ImGui::GetCursorStartPos().x + 280 * s);
    ImGui::Spacing();
    const float bw = 90 * s;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - bw));
    if (ImGui::Button((L2("OK", "OK") + "##msgok").c_str(), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        msgBoxes.pop_front();
}

// ============================================================================ model guide ("?" next to the model list)

void DialogEvent::FixModeForModel()
{
    const ModelEntry* cm = CurrentModel();
    if (!cm || radioMode == 3) return; // Non-AI Scale uses no model
    if (!cm->CanMagnify() && radioMode != 2) radioMode = 2;   // denoise only
    if (!cm->AnyDenoise() && radioMode != 1) radioMode = 1;   // magnify only
    // built-in cleanup (cannot be turned off): only "Scale only"
    if (cm->BuiltInCleanup() && cm->CanMagnify()) radioMode = 1;
    if ((cm->engine != EngineRealESRGAN || cm->NoiseLevelAvailable(0)) && radioMode != 1 && !cm->NoiseLevelAvailable(radioNoise))
    {
        // nearest available level
        for (int d = 1; d < 4; d++)
        {
            if (radioNoise - d >= 0 && cm->NoiseLevelAvailable(radioNoise - d)) { radioNoise -= d; break; }
            if (radioNoise + d <= 3 && cm->NoiseLevelAvailable(radioNoise + d)) { radioNoise += d; break; }
        }
    }
}

namespace
{
    struct UseCase { const char* content; const char* best; const char* also; const char* avoid; };
    const UseCase g_useCases[] = {
        {"Anime / manga / 2D illustration / digital painting",
         "Real-CUGAN SE (sharper), waifu2x CUnet (most faithful)",
         "Real-ESRGAN x4plus anime (strongest cleanup)",
         "the photo models (they add photo texture)"},
        {"Line art, manga / comic scans, sketches",
         "Real-CUGAN Pro",
         "Real-CUGAN SE, waifu2x CUnet",
         "the photo models (can thicken or bend lines)"},
        {"Anime screenshots, video frames, cel animation",
         "Real-ESRGAN animevideo v3 (fast)",
         "Real-CUGAN SE (more detail, slower)",
         "-"},
        {"Real-life photos (clean or lightly compressed)",
         "NMKD Superscale (natural detail)",
         "NMKD Siax (sharper, adjustable detail), LSDIR Compact (fast), Real-ESRGAN General (fast, adjustable denoise), RealESRNet x4plus (most faithful), Real-ESRGAN x4plus (strong denoise), "
         "BSRGAN (2x, strong denoise), Nomos2 otf (only good in special cases: clean, detailed photos)",
         "the anime / illustration models (painted look)"},
        {"Noisy or grainy photos, low-light shots",
         "Real-ESRGAN General (denoise Level 2-3)",
         "NMKD Superscale, Real-ESRGAN x4plus, BSRGAN (2x), "
         "NomosWebPhoto (only good in special cases: camera / phone noise in an otherwise good photo)",
         "NMKD Siax (keeps and sharpens the noise)"},
        {"JPEG-damaged, web or social media photos",
         "Nomos8kSC (repairs JPEG / compression)",
         "Real-ESRGAN x4plus, Real-ESRGAN General (denoise Level 2-3), LSDIR Compact (denoise Level 0-1)",
         "waifu2x (cannot restore lost detail)"},
        {"Old or blurry photos",
         "Real-ESRGAN x4plus (strongest restoration)",
         "Nomos8kSC, NMKD Superscale",
         "waifu2x (cannot restore lost detail)"},
        {"Photorealistic 3D renders (PBR, archviz, product, games)",
         "NMKD Siax (crisp textures, adjustable detail)",
         "NMKD Superscale, RealESRNet x4plus (no invented texture), LSDIR Compact (Scale only, fast), Real-ESRGAN General (denoise Level 0-1)",
         "the anime / illustration models, Real-ESRGAN x4plus (can wax skin and fabric)"},
        {"Noisy 3D renders (low samples)",
         "Real-ESRGAN General (denoise Level 2-3)",
         "NMKD Superscale, Real-ESRGAN x4plus",
         "NMKD Siax (sharpens the noise)"},
        {"Stylized / toon / cel-shaded 3D, game art, Pixar-like",
         "Real-CUGAN SE (sharper), waifu2x CUnet (most faithful)",
         "Real-ESRGAN x4plus anime",
         "the photo models (they add photo texture)"},
        {"Screenshots with text, UI, charts, diagrams",
         "waifu2x CUnet",
         "waifu2x UpRGB",
         "Real-ESRGAN and the photo models (can deform letters)"},
        {"Pixel art",
         "none - these models smooth the pixels",
         "use a nearest-neighbour integer resize instead",
         "all models"},
        {"Weak GPU / huge batches / speed first",
         "waifu2x UpRGB (2D), Real-ESRGAN General or LSDIR Compact (photo)",
         "Real-ESRGAN animevideo v3, waifu2x UpPhoto",
         "the heavy 4x models (Real-ESRGAN x4plus, RealESRNet x4plus, Nomos8kSC, NMKD)"},
    };

    struct ModelDoc { const char* title; const char* engine; const char* scales; const char* denoise; const char* speed; const char* notes; };
    const ModelDoc g_modelDocs[] = {
        {"Real-CUGAN SE", "Real-CUGAN (Bilibili, 2022)", "2x, 3x, 4x",
         "Level 0 = conservative (2x/3x/4x), Level 1 and 2 (2x only), Level 3 (2x/3x/4x); Scale only = no denoise",
         "medium (about like waifu2x CUnet)",
         "Sharpest model for 2D art: crisper and cleaner than waifu2x CUnet while keeping the drawing style. It redraws edges, "
         "so run it once: passing a picture through it again and again adds lines and coloured outlines. "
         "The 'Real-CUGAN sync gap' option (Preferences) keeps the colour statistics of big images consistent between tiles."},
        {"Real-CUGAN Pro", "Real-CUGAN (Bilibili, 2022)", "2x, 3x",
         "Level 0 = conservative, Level 3 = denoise; Scale only = no denoise (no Level 1/2)",
         "medium",
         "Stronger and sharper detail reconstruction than SE, good for line art; can over-sharpen soft paintings. No 4x network (4x = 2x + 2x)."},
        {"Real-CUGAN NoSE", "Real-CUGAN (Bilibili, 2022)", "2x",
         "none (scale only)",
         "fastest Real-CUGAN",
         "No-denoise variant for clean sources; sync gap is not used."},
        {"NMKD Superscale", "ESRGAN (Nmkd, 2020, WTFPL)", "4x only",
         "no levels - built-in cleanup of noise and compression",
         "slow (heavy network, like Real-ESRGAN x4plus)",
         "Made for realistic images and photos with some noise and compression: natural-looking detail and skin, "
         "less over-sharpening than NMKD Siax. A good first choice for photos and photorealistic renders."},
        {"NMKD Siax", "ESRGAN (Nmkd, WTFPL)", "4x only",
         "no denoise levels - light built-in cleanup. Detail level: Faithful / Balanced / Detailed / Maximum = 40 / 60 / 80 / 100 % Siax",
         "slow (heavy network, like Real-ESRGAN x4plus)",
         "Universal model for clean and lightly compressed images (JPEG quality 75 or better): crisp, detailed textures. "
         "It keeps the noise of noisy images - use Real-ESRGAN General or NMKD Superscale for those. "
         "The Detail level blends it with ESRGAN PSNR, the soft model it was trained from: lower levels are softer and invent less texture, Maximum is plain Siax."},
        {"Nomos8kSC", "ESRGAN (Helaman, 2023, CC-BY-4.0)", "4x only",
         "no levels - built-in JPEG / compression repair",
         "slow (heavy network, like Real-ESRGAN x4plus)",
         "Trained on real photos (Nomos8k) with JPEG and compression damage: the best choice for web, chat and social media pictures "
         "and other compressed photos. Can smooth very clean images a little."},
        {"Real-ESRGAN General", "Real-ESRGAN (Tencent ARC, 2022)", "4x only",
         "Level 0-3 = denoise strength 25 / 50 / 75 / 100 %; Scale only = weakest (0 %)",
         "fast (small network, like animevideo v3)",
         "General model for real-world photos (official realesr-general-x4v3). Made from the official general and weak-denoise networks, "
         "blended at five strengths, so the denoise can be turned down - unlike Real-ESRGAN x4plus. "
         "A little less detail than the heavy 4x models, but much faster and lighter on GPU memory."},
        {"LSDIR Compact", "Real-ESRGAN Compact (Helaman, 2023, CC BY 4.0)", "4x only",
         "Scale only = no cleanup (most detail); Level 0 = JPEG cleanup, Level 1-2 = more, Level 3 = strongest (blur, noise and JPEG)",
         "fast (small network, like animevideo v3)",
         "Photo model trained on the large LSDIR photo set, made from the author's three version-3 networks: "
         "Scale only keeps the most detail of clean, good-quality images such as clean 3D renders, and the levels add more and more cleanup "
         "for compressed or noisy images (Level 1 is the author's own blend). Less detail than the heavy 4x models, but much faster."},
        {"RealESRNet x4plus", "Real-ESRGAN (Tencent ARC, 2021)", "4x only",
         "no levels - mild built-in cleanup",
         "slowest (heavy network, same as Real-ESRGAN x4plus)",
         "Real-ESRGAN x4plus before its GAN training: softer, but it does not invent texture. "
         "Good for clean renders and photos when faithfulness matters more than crispness."},
        {"Real-ESRGAN x4plus", "Real-ESRGAN (Tencent ARC, 2021)", "2x (x2plus), 4x",
         "no levels - it always removes noise, JPEG artifacts and blur by itself",
         "slowest (heavy network)",
         "Good for photos and realistic 3D, with strong built-in restoration that helps old, blurry or damaged photos - but its denoise "
         "cannot be turned down: it can wax skin and fabric or invent small details. If it wipes out details, use NMKD Superscale, "
         "Real-ESRGAN General or RealESRNet x4plus. 2x uses the official native 2x network (x2plus), about 4 times faster than 4x; "
         "3x runs the 4x network and shrinks the result. Very slow on CPU (minutes per image)."},
        {"BSRGAN", "ESRGAN (cszn, 2021, Apache-2.0)", "2x",
         "no levels - built-in cleanup of noise, blur and JPEG",
         "slow (heavy network, like Real-ESRGAN x4plus)",
         "Research model (BSRGAN, ICCV 2021) trained on real-world damage: noise, blur and JPEG. A second native 2x photo model "
         "next to Real-ESRGAN x2plus, with a similar strong denoise and a slightly different look. 3x and 4x run the 2x network twice."},
        {"Nomos2 otf", "ESRGAN (Helaman, 2024, CC-BY-4.0)", "4x only",
         "no levels - built-in cleanup of noise and compression",
         "slow (heavy network, like Real-ESRGAN x4plus)",
         "Only good in special cases. A newer photo model from the author of Nomos8kSC: on clean, detailed photos (fur, hair, plants) "
         "it gives more detail than Nomos8kSC, but it can look harsh, and on small or badly damaged images it keeps JPEG blocks "
         "and adds texture. Use Nomos8kSC for those."},
        {"NomosWebPhoto", "ESRGAN (Helaman, 2024, CC-BY-4.0)", "4x only",
         "no levels - built-in repair of noise, lens blur and JPEG / WebP",
         "slow (heavy network, like Real-ESRGAN x4plus)",
         "Only good in special cases. Trained on realistic camera noise, lens blur and JPEG / WebP re-compression: on noisy camera "
         "or phone photos in otherwise good shape it removes the noise very cleanly, but on old, tiny or badly damaged images it adds "
         "speckles or a cracked-paint texture and keeps JPEG blocks. Use Nomos8kSC or Real-ESRGAN x4plus for those."},
        {"Real-ESRGAN x4plus anime", "Real-ESRGAN (Tencent ARC, 2021)", "4x only",
         "no levels - built-in restoration",
         "fast (small 6-block network)",
         "Strong cleanup for illustrations: very clean lines and flat colours, but loses fine texture and can thicken lines."},
        {"Real-ESRGAN animevideo v3", "Real-ESRGAN (Tencent ARC, 2022)", "2x, 3x, 4x",
         "no levels - built-in restoration",
         "very fast (tiny network)",
         "Made for anime video frames and screenshots; a bit less detail than x4plus anime."},
        {"waifu2x CUnet", "waifu2x (nagadomi, 2018)", "2x (and 1x denoise)",
         "Level 0-3 (higher = stronger)",
         "slow",
         "Most faithful to the original 2D artwork, softer than Real-CUGAN. Has a true denoise-only network and is safe for repeated denoising."},
        {"waifu2x UpResNet10", "waifu2x (nagadomi, 2018)", "2x",
         "Level 0-3 (denoise only = 2x then shrink, like waifu2x-caffe)",
         "medium",
         "Between UpRGB and CUnet in quality and speed. Converted from waifu2x-caffe for this program."},
        {"waifu2x UpRGB", "waifu2x (nagadomi, 2017)", "2x",
         "Level 0-3 (denoise only = 2x then shrink)",
         "fastest",
         "Quick 2D upscaling; a little softer than CUnet."},
        {"waifu2x UpPhoto", "waifu2x (nagadomi, 2017)", "2x",
         "Level 0-3 (denoise only = 2x then shrink)",
         "fast",
         "Light, fast and faithful, with an adjustable denoise level. The newer photo models (NMKD, Nomos8kSC, Real-ESRGAN General) "
         "restore much more detail; UpPhoto is the light choice for weak GPUs or very large batches."},
    };

    const char* const g_notes[] = {
        "GPU: every model runs on any GPU with Vulkan - NVIDIA GTX 600 series and newer (e.g. GTX 1050), AMD GCN and newer (e.g. RX 470/570), "
        "Intel HD 500 and newer, Iris Xe and Arc. No CUDA is needed. If 'Re-Detect GPU' finds nothing, update the graphics driver.",
        "CPU: used only when no Vulkan GPU is found (or when CPU is selected). Every model works on any x86-64 Intel / AMD CPU, "
        "but 10-100x slower than a GPU; the heavy 4x models (Real-ESRGAN x4plus, RealESRNet x4plus, Nomos8kSC, NMKD) can take minutes per image.",
        "Heavy 4x models (Real-ESRGAN x4plus, RealESRNet x4plus, Nomos8kSC, NMKD Siax / Superscale): each GPU converts one image at a time, "
        "whatever Thread(s) says, so they do not run out of GPU memory. They need about half the split size of the other models.",
        "GPU memory: Split size 0 = automatic from the free memory, so 2 GB cards work. If a conversion fails or gives black / broken "
        "output, set a smaller split size (e.g. 100 or 64).",
        "Any scale works: the native passes (x2 / x3 / x4) are run until the target size is reached, then the image is resized exactly "
        "(rate, width, height or width x height).",
        "Denoise level means different things: waifu2x 0-3 = stronger and stronger; Real-CUGAN 0 = conservative, 1-3 = denoise; "
        "Real-ESRGAN General 0-3 = denoise strength 25-100 %; LSDIR Compact 0-3 = more and more cleanup; "
        "the other Real-ESRGAN, NMKD and Nomos8kSC models have none (restoration is built in). "
        "'Scale only' never denoises (Real-ESRGAN General: weakest; LSDIR Compact: no cleanup).",
        "Transparency (alpha) is enlarged with bicubic interpolation by all engines; colour is processed by the network.",
        "AI upscalers can invent detail (textures, letters). Check the result before using it for text, documents or anything where accuracy matters.",
    };
}

// one table row with every cell centred: each wrapped line horizontally in its column, and the whole text vertically in
// the row (the tallest cell sets the row height). colors[c] == nullptr: the normal text colour
static void CenteredTableRow(const std::vector<std::string>& cells, const std::vector<const ImVec4*>& colors)
{
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize(), lh = ImGui::GetTextLineHeight();
    const int n = (int)cells.size();
    std::vector<std::vector<std::pair<const char*, const char*>>> lines(n);
    float tallest = 0;
    for (int c = 0; c < n; c++)
    {
        ImGui::TableSetColumnIndex(c);
        const float w = std::max(1.0f, ImGui::GetContentRegionAvail().x);
        const char* p = cells[c].c_str();
        const char* end = p + cells[c].size();
        while (p < end)
        {
            const char* nl = (const char*)memchr(p, '\n', end - p);
            const char* le = nl ? nl : end;
            if (p == le) lines[c].push_back({p, p});
            while (p < le)
            {
                const char* br = font->CalcWordWrapPosition(size, p, le, w);
                if (br <= p) br = p + 1;
                const char* te = br;
                while (te > p && te[-1] == ' ') te--;
                lines[c].push_back({p, te});
                p = br;
                while (p < le && *p == ' ') p++;
            }
            p = nl ? nl + 1 : end;
        }
        tallest = std::max(tallest, lines[c].size() * lh);
    }
    for (int c = 0; c < n; c++)
    {
        ImGui::TableSetColumnIndex(c);
        const float w = ImGui::GetContentRegionAvail().x;
        const ImVec2 p0 = ImGui::GetCursorPos();
        float y = p0.y + (tallest - lines[c].size() * lh) * 0.5f;
        if (c < (int)colors.size() && colors[c]) ImGui::PushStyleColor(ImGuiCol_Text, *colors[c]);
        for (const auto& l : lines[c])
        {
            const float tw = font->CalcTextSizeA(size, FLT_MAX, 0.0f, l.first, l.second).x;
            ImGui::SetCursorPos(ImVec2(p0.x + std::max(0.0f, (w - tw) * 0.5f), y));
            ImGui::TextUnformatted(l.first, l.second);
            y += lh;
        }
        if (c < (int)colors.size() && colors[c]) ImGui::PopStyleColor();
        // the cell takes the full row height
        ImGui::SetCursorPos(ImVec2(p0.x, p0.y + tallest));
        ImGui::Dummy(ImVec2(0, 0));
    }
}

void DialogEvent::DrawModelHelp(float s, bool& close)
{
    // drawn into its own os window (see AppMain), filling it
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##modelhelpwin", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

    const float bh = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("##helpbody", ImVec2(0, -bh), ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);

    ImGui::SeparatorText(T("Which model for which picture").c_str());
    if (ImGui::BeginTable("##usecases", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn(T("Picture").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableSetupColumn(T("Best").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn(T("Also good").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.5f);
        ImGui::TableSetupColumn(T("Avoid").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.1f);
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        CenteredTableRow({T("Picture"), T("Best"), T("Also good"), T("Avoid")}, {});
        for (const auto& u : g_useCases)
        {
            ImGui::TableNextRow();
            CenteredTableRow({T(u.content), T(u.best), T(u.also), T(u.avoid)}, {});
        }
        ImGui::EndTable();
    }

    ImGui::Spacing();
    ImGui::SeparatorText(T("The models").c_str());
    for (const auto& d : g_modelDocs)
    {
        bool installed = false;
        for (const auto& m : models)
            for (const auto& b : g_builtinModels)
                if (m.folder == b.folder && std::string(b.fallbackTitle).rfind(d.title, 0) == 0) installed = true;
        std::string head = std::string(d.title) + (installed ? std::string() : "   " + T("(not installed)"));
        if (ImGui::CollapsingHeader(head.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Indent(10 * s);
            if (ImGui::BeginTable(d.title, 2, ImGuiTableFlags_SizingStretchProp))
            {
                ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 110 * s);
                ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch);
                const char* keys[5] = {"Engine", "Native scales", "Denoise", "Speed", "Notes"};
                const char* vals[5] = {d.engine, d.scales, d.denoise, d.speed, d.notes};
                for (int i = 0; i < 5; i++)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextDisabled("%s", T(keys[i]).c_str());
                    ImGui::TableNextColumn(); ImGui::TextWrapped("%s", T(vals[i]).c_str());
                }
                ImGui::EndTable();
            }
            ImGui::Unindent(10 * s);
            ImGui::Spacing();
        }
    }

    ImGui::Spacing();
    ImGui::SeparatorText(T("Good to know").c_str());
    for (const char* n : g_notes)
    {
        ImGui::Bullet();
        ImGui::SameLine();
        ImGui::TextWrapped("%s", T(n).c_str());
    }
    ImGui::EndChild();

    const float bw = 90 * s;
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw);
    if (ImGui::Button((L2("OK", "OK") + "##helpok").c_str(), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        close = true;
    ImGui::End();
}

// ============================================================================ scale rate box: digits + at most 2 decimals

// "", "2", "2.", "2.5", "2.25", ".5" are accepted while typing; anything else is refused
bool DialogEvent::IsValidRateText(const char* s)
{
    int dots = 0, decimals = 0;
    for (const char* p = s; *p; p++)
    {
        if (*p == '.')
        {
            if (++dots > 1) return false;
        }
        else if (*p >= '0' && *p <= '9')
        {
            if (dots == 1 && ++decimals > 2) return false;
        }
        else
            return false;
    }
    return true;
}

int DialogEvent::ScaleRatioCallback(ImGuiInputTextCallbackData* data)
{
    DialogEvent* self = (DialogEvent*)data->UserData;
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
    {
        // typed or pasted character: only 0-9 and the decimal point get in
        const ImWchar c = data->EventChar;
        if ((c >= '0' && c <= '9') || c == '.') return 0;
        self->scaleRateWarn = true;
        return 1;
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
    {
        if (IsValidRateText(data->Buf))
            self->scaleRatioLastValid = data->Buf;
        else
        {
            // 3rd decimal or 2nd point: undo the edit
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, self->scaleRatioLastValid.c_str());
            data->CursorPos = data->BufTextLen;
            data->SelectionStart = data->SelectionEnd = data->CursorPos;
            self->scaleRateWarn = true;
        }
    }
    return 0;
}

bool DialogEvent::SetScaleRatioText(const std::string& s)
{
    std::string t = Trim(s);
    bool exact = IsValidRateText(t.c_str());
    if (!exact)
    {
        double d;
        if (ParseDouble(t, d) && d > 0.0)
            t = Format("%.2f", d);
        else
            t = "1.00";
    }
    CopyStr(editScaleRatio, sizeof(editScaleRatio), t);
    scaleRatioLastValid = t;
    return exact;
}

void DialogEvent::ShowScaleRateWarning()
{
    const std::string text = L2("MessageScaleRateFormatError",
        "The scale rate supports numbers only (0-9) with at most 2 decimal places, e.g. 1.5 or 2.25.\n"
        "Other characters and more decimals are not supported.\n\n"
        "For an exact size, use \"<Width>\", \"<Height>\" or \"<Width>x<Height>\" instead.");
    // one warning at a time, not one per key press
    for (const auto& m : msgBoxes)
        if (m.text == text) return;
    MessageBox(text, L("MessageTitleError"), IconWarning);
}

// ============================================================================ <Width> / <Height> boxes: digits only

int DialogEvent::DigitsOnlyCallback(ImGuiInputTextCallbackData* data)
{
    DialogEvent* self = (DialogEvent*)data->UserData;
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
    {
        const ImWchar c = data->EventChar;
        if (c >= '0' && c <= '9') return 0;
        self->scaleNumWarn = true;
        return 1;
    }
    return 0;
}

// output quality: digits only; the whole text must be empty or a whole number of the format's range without a leading zero
int DialogEvent::QualityCallback(ImGuiInputTextCallbackData* data)
{
    DialogEvent* self = (DialogEvent*)data->UserData;
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
    {
        const ImWchar c = data->EventChar;
        if (c >= '0' && c <= '9') return 0;
        self->qualityWarn = true;
        return 1;
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
    {
        const int fi = self->outExtIndex;
        const int qmin = fi >= 0 && fi < g_output_format_count ? g_output_formats[fi].quality_min : 0;
        const int qmax = fi >= 0 && fi < g_output_format_count ? g_output_formats[fi].quality_max : 100;
        const std::string t(data->Buf, data->BufTextLen);
        bool ok = t.empty();
        if (!ok && t.size() <= 3 && !(t.size() > 1 && t[0] == '0'))
        {
            const int v = atoi(t.c_str());
            ok = v >= qmin && v <= qmax;
        }
        if (ok)
            self->qualityLastValid = t;
        else
        {
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, self->qualityLastValid.c_str());
            data->CursorPos = data->BufTextLen;
            data->SelectionStart = data->SelectionEnd = data->CursorPos;
            self->qualityWarn = true;
        }
    }
    return 0;
}

void DialogEvent::ShowQualityWarning()
{
    const int fi = outExtIndex;
    const int qmin = fi >= 0 && fi < g_output_format_count ? g_output_formats[fi].quality_min : 0;
    const int qmax = fi >= 0 && fi < g_output_format_count ? g_output_formats[fi].quality_max : 100;
    const std::string text = Format(T("Output quality accepts a whole number from %d to %d only, without leading zeros (e.g. 0, 5, 95).").c_str(), qmin, qmax);
    for (const auto& m : msgBoxes)
        if (m.text == text) return;
    MessageBox(text, L("MessageTitleError"), IconWarning);
}

// Split size / Thread(s): digits only; the whole text must be empty (while typing) or a whole number of the range
static int RangeEditCallback(ImGuiInputTextCallbackData* data, int lo, int hi, std::string& lastValid, bool& warn)
{
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
    {
        const ImWchar c = data->EventChar;
        if (c >= '0' && c <= '9') return 0;
        warn = true;
        return 1;
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
    {
        const std::string t(data->Buf, data->BufTextLen);
        if (t.empty() || IsIntTextIn(t, lo, hi))
            lastValid = t;
        else
        {
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, lastValid.c_str());
            data->CursorPos = data->BufTextLen;
            data->SelectionStart = data->SelectionEnd = data->CursorPos;
            warn = true;
        }
    }
    return 0;
}

int DialogEvent::SplitSizeCallback(ImGuiInputTextCallbackData* data)
{
    DialogEvent* self = (DialogEvent*)data->UserData;
    return RangeEditCallback(data, 0, MaxSplitSize, self->splitLastValid, self->splitWarn);
}

int DialogEvent::ThreadsCallback(ImGuiInputTextCallbackData* data)
{
    DialogEvent* self = (DialogEvent*)data->UserData;
    return RangeEditCallback(data, 1, MaxBatchSizeList, self->threadsLastValid, self->threadsWarn);
}

std::string DialogEvent::SplitSizeRangeText() const
{
    return Format(T("Split size accepts a whole number from 0 to %d only, without leading zeros.\n"
        "0 = automatic, 1 = no split.").c_str(), MaxSplitSize);
}

std::string DialogEvent::ThreadsRangeText() const
{
    return Format(T("Thread(s) accepts a whole number from 1 to %d only, without leading zeros.").c_str(), MaxBatchSizeList);
}

// one warning at a time, not one per key press
void DialogEvent::ShowOnceWarning(const std::string& text)
{
    for (const auto& m : msgBoxes)
        if (m.text == text) return;
    MessageBox(text, L("MessageTitleError"), IconWarning);
}

void DialogEvent::ShowScaleNumWarning()
{
    const std::string text = L2("MessageScaleNumFormatError",
        "<Width> and <Height> accept whole numbers only (0-9), e.g. 1920 or 1080.\n"
        "Other characters are not supported.");
    for (const auto& m : msgBoxes)
        if (m.text == text) return;
    MessageBox(text, L("MessageTitleError"), IconWarning);
}

// ============================================================================ <Width>x<Height> box: "<digits>x<digits>" only

// accepted while typing: "", "1920", "1920x", "1920x1080" (and "x1080")
bool DialogEvent::IsValidWHText(const char* s)
{
    int xs = 0;
    for (const char* p = s; *p; p++)
    {
        if (*p == 'x')
        {
            if (++xs > 1) return false;
        }
        else if (*p < '0' || *p > '9')
            return false;
    }
    return true;
}

int DialogEvent::ScaleWHCallback(ImGuiInputTextCallbackData* data)
{
    DialogEvent* self = (DialogEvent*)data->UserData;
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
    {
        ImWchar c = data->EventChar;
        if (c == 'X') { data->EventChar = 'x'; return 0; } // accept "1920X1080" as typed, stored lower case
        if ((c >= '0' && c <= '9') || c == 'x') return 0;
        self->scaleWHWarn = true;
        return 1;
    }
    if (data->EventFlag == ImGuiInputTextFlags_CallbackEdit)
    {
        if (IsValidWHText(data->Buf))
            self->scaleWHLastValid = data->Buf;
        else
        {
            // a second "x": undo the edit
            data->DeleteChars(0, data->BufTextLen);
            data->InsertChars(0, self->scaleWHLastValid.c_str());
            data->CursorPos = data->BufTextLen;
            data->SelectionStart = data->SelectionEnd = data->CursorPos;
            self->scaleWHWarn = true;
        }
    }
    return 0;
}

bool DialogEvent::SetScaleWHText(const std::string& s)
{
    std::string t = Trim(s);
    for (auto& c : t) if (c == 'X') c = 'x';
    const bool ok = IsValidWHText(t.c_str());
    if (!ok || t == "0") t.clear();
    CopyStr(editScaleWH, sizeof(editScaleWH), t);
    scaleWHLastValid = t;
    // <Width>x<Height> uses the Width and Height boxes
    const size_t xp = t.find('x');
    if (xp != std::string::npos)
    {
        CopyStr(editScaleWidth, sizeof(editScaleWidth), t.substr(0, xp));
        CopyStr(editScaleHeight, sizeof(editScaleHeight), t.substr(xp + 1));
    }
    return ok;
}

void DialogEvent::ShowScaleWHWarning()
{
    const std::string text = L2("MessageScaleWHFormatError",
        "<Width>x<Height> accepts only the form <width>x<height> with numbers, e.g. 1920x1080 or 2560x1440.\n"
        "Other characters are not supported.");
    for (const auto& m : msgBoxes)
        if (m.text == text) return;
    MessageBox(text, L("MessageTitleError"), IconWarning);
}

// ============================================================================ split size / thread(s) guide ("?" buttons)

void DialogEvent::DrawSpeedHelp(float s, bool& close)
{
    // drawn into its own os window (see AppMain), filling it
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##speedhelpwin", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

    const float bh = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("##speedbody", ImVec2(0, -bh), ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);

    auto bullet = [this](const char* t) {
        ImGui::Bullet();
        ImGui::SameLine();
        ImGui::TextWrapped("%s", T(t).c_str());
    };

    ImGui::SeparatorText(T("Split size").c_str());
    bullet("The image is processed in square pieces (tiles) of this size, so that even huge images fit into the GPU memory. "
           "The pieces overlap and are stitched back together, so the size does not change the result.");
    bullet("0 = automatic (recommended): chosen for each model from the free GPU memory "
           "(about 400 with 8 GB or more, 200 with 4 GB, 100 with 2 GB).");
    bullet("1 = no split: the whole picture is processed in one piece. Good for small pictures; a big one needs a lot of GPU memory (if it runs out, the picture is retried with smaller pieces).");
    bullet("Bigger = a little faster (fewer pieces) but needs more GPU memory. Too big and the conversion fails, "
           "gives a black / broken image or the graphics driver resets.");
    bullet("Smaller = less GPU memory, slower. Very small pieces (below about 32) are much slower.");
    bullet("If a conversion fails with 0: try 200, then 100, then 64.");
    bullet("The list shows sizes that divide the picture evenly (like waifu2x-caffe) and the presets from crop_size_list.txt; "
           "any whole number can be typed (0 = automatic, 1 = no split).");
    bullet("The heavy 4x models (Real-ESRGAN x4plus, RealESRNet x4plus, Nomos8kSC, NMKD Siax / Superscale) need about half the split size of the others for the same memory.");
    bullet("Real-CUGAN: with 'sync gap' 0 (Preferences) neighbouring pieces can differ slightly in tone on big images; the default 3 avoids it.");
    bullet("CPU fallback: 400 by default, limited by the system memory instead of the GPU memory.");

    ImGui::Spacing();
    ImGui::SeparatorText(T("Thread(s)").c_str());
    bullet("GPU: how many images are converted on the GPU at the same time. Reading and saving run in their own threads "
           "(1 for reading, 2 for saving).");
    bullet("It speeds up folders and many files: the GPU keeps working while other images are being read or written. "
           "A single image is not converted faster by more threads.");
    bullet("Every thread needs its own GPU memory. With Split size 0 the automatic size gets smaller when more threads run.");
    bullet("Recommended: 1-2 for 2-4 GB cards (e.g. GTX 1050), 2 (default) for most GPUs, 3-4 for strong GPUs with many small images. "
           "Too many = out of memory, or no gain.");
    bullet("CPU fallback: the number of CPU cores used for the network. Set it to your core count for the best CPU speed.");

    ImGui::Spacing();
    ImGui::SeparatorText(T("Neither changes the quality").c_str());
    ImGui::TextWrapped("%s", T("Split size and Thread(s) only change speed and memory use. The picture comes out the same; "
                               "quality is decided by the model and the denoise level.").c_str());
    ImGui::EndChild();

    const float bw = 90 * s;
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw);
    if (ImGui::Button((L2("OK", "OK") + "##speedok").c_str(), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        close = true;
    ImGui::End();
}

// ============================================================================ Non-AI filter guide ("?" next to Filter / Anti-Ringing)

void DialogEvent::DrawFilterHelp(float s, bool& close)
{
    // drawn into its own os window (see AppMain), filling it
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::Begin("##filterhelpwin", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

    const float bh = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    ImGui::BeginChild("##filterbody", ImVec2(0, -bh), ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);

    auto bullet = [this](const std::string& t) {
        ImGui::Bullet();
        ImGui::SameLine();
        ImGui::TextWrapped("%s", t.c_str());
    };

    ImGui::TextWrapped("%s", T("Non-AI Scale resizes with a classic filter, like madVR or an image editor: no model, nothing is invented, "
                               "and the result is the same on every computer.").c_str());
    ImGui::Spacing();
    // comparison table like madVR's: how each filter (and taps) behaves when enlarging
    ImGui::SeparatorText(T("Filter comparison (enlarging)").c_str());
    {
        // 0 none, 1 very low, 2 low, 3 medium, 4 high, 5 very high; speed 0 very fast .. 4 very slow
        struct Row { const char* name; int sharp, ring, alias, blur, speed; const char* best; };
        static const Row rows[] = {
            {"Nearest Neighbor", 5, 0, 5, 0, 0, "Pixel art at 2x, 3x or 4x"},
            {"Bilinear", 2, 0, 3, 4, 0, "Quick previews"},
            {"Bicubic Mitchell", 2, 1, 2, 3, 1, "Any picture: safe and soft, no halos"},
            {"Bicubic Catmull-Rom", 3, 2, 3, 2, 1, "A sharper bicubic, slight halos"},
            {"Lanczos 2-tap", 3, 2, 3, 2, 1, "Sharper than bicubic, few halos"},
            {"Lanczos 3-tap", 4, 3, 2, 1, 2, "Photos and drawings (with Anti-Ringing)"},
            {"Lanczos 4-tap", 4, 4, 2, 1, 2, "The most detail (with Anti-Ringing)"},
            {"Lanczos 8-tap", 5, 5, 1, 1, 3, "Rarely needed: strong halos"},
            {"Spline36", 4, 2, 2, 1, 2, "Photos and drawings: clean edges"},
            {"Jinc 3-tap", 4, 3, 1, 1, 3, "Enlarging: smooth diagonal edges"},
            {"Jinc 4-tap", 5, 4, 1, 1, 3, "Enlarging, sharper"},
            {"Jinc 8-tap", 5, 5, 1, 1, 4, "Rarely needed: very slow"},
        };
        const std::string level[6] = {T("None"), T("Very low"), T("Low"), T("Medium"), T("High"), T("Very high")};
        const std::string speed[5] = {T("Very fast"), T("Fast"), T("Medium"), T("Slow"), T("Very slow")};
        // colour of a rating: green = good, red = bad (sharpness is good when high, the artifacts when low)
        auto good = [](int v) { return ImVec4(0.45f + 0.1f * v, 0.85f - 0.09f * v, 0.45f, 1.0f); };
        const ImGuiTableFlags tf = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable("##filtertable", 7, tf))
        {
            ImGui::TableSetupColumn(T("Filter").c_str(), 0, 1.25f);
            ImGui::TableSetupColumn(T("Sharpness").c_str(), 0, 0.8f);
            ImGui::TableSetupColumn(T("Ringing (halos)").c_str(), 0, 0.8f);
            ImGui::TableSetupColumn(T("Aliasing (jaggies)").c_str(), 0, 0.8f);
            ImGui::TableSetupColumn(T("Blur").c_str(), 0, 0.8f);
            ImGui::TableSetupColumn(T("Speed").c_str(), 0, 0.8f);
            ImGui::TableSetupColumn(T("Best for").c_str(), 0, 1.9f);
            ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
            {
                std::vector<std::string> head;
                for (int c = 0; c < 7; c++) head.push_back(ImGui::TableGetColumnName(c));
                CenteredTableRow(head, {});
            }
            for (const Row& r : rows)
            {
                ImGui::TableNextRow();
                const ImVec4 cs = good(5 - r.sharp), cr = good(r.ring), ca = good(r.alias), cb = good(r.blur), cp = good(r.speed + (r.speed > 2 ? 1 : 0));
                CenteredTableRow({T(r.name), level[r.sharp], level[r.ring], level[r.alias], level[r.blur], speed[r.speed], T(r.best)},
                                 {nullptr, &cs, &cr, &ca, &cb, &cp, nullptr});
            }
            ImGui::EndTable();
        }
    }
    bullet(T("Ringing: thin bright or dark outlines along hard edges. Aliasing: jagged, stair-stepped diagonal edges. "
             "Blur: soft, less detailed edges. Every filter trades these against each other."));
    bullet(T("Taps (Lanczos 2 / 3 / 4 / 8, Jinc 3 / 4 / 8): how far the filter looks around each pixel. More taps = sharper, "
             "with more halos, and slower. 3-tap is the usual choice. The other filters have a fixed size: Taps is greyed out."));
    bullet(T("Shrinking: every filter is widened so that no detail is skipped, which removes aliasing. Bicubic Mitchell, Catmull-Rom "
             "and Lanczos 3-tap with linear light give the best results; Nearest Neighbor drops pixels and can form patterns (moiré)."));

    ImGui::Spacing();
    ImGui::SeparatorText(T("Anti-Ringing").c_str());
    bullet(T("Sharp filters (Catmull-Rom, Lanczos, Spline36, Jinc) draw thin bright or dark outlines (halos, ringing) along hard edges. "
             "Anti-Ringing keeps every new pixel within the brightness of the source pixels nearest to it."));
    bullet(T("Off: no change. Relaxed: removes most halos and keeps the picture sharp. Strict (Soft): removes all halos, "
             "but the picture becomes a little softer."));
    bullet(T("Nearest Neighbor, Bilinear and Bicubic Mitchell create (almost) no halos: Anti-Ringing shows Off and is greyed out. "
             "Your choice is kept and comes back with a sharper filter."));

    ImGui::Spacing();
    ImGui::SeparatorText(T("Scale in linear light (Downscaling Only)").c_str());
    bullet(T("Preferences > Non-AI Filters Settings. Pictures are stored with gamma: averaging the stored values makes thin bright "
             "lines and dots darker when a picture is shrunk. In linear light the brightness stays right."));
    bullet(T("Used only when the picture gets smaller (no side gets bigger and at least one gets smaller). When enlarging it would "
             "make the halos stronger, so it is skipped."));

    ImGui::Spacing();
    ImGui::SeparatorText(T("Color Debanding").c_str());
    bullet(T("Smooths away colour banding that is already in the picture: visible steps in skies, shadows and soft gradients, "
             "common in game art, old renders and compressed JPGs. Only flat areas are changed; edges, lines and texture are kept."));
    bullet(T("It runs first, before the filter (Preferences > Non-AI Filters Settings) or before AI Conversion "
             "(Preferences > Models Settings > Pre-AI Conversion Settings), so the steps are not sharpened. "
             "Low: narrow bands, Medium: wider ones, High: also very wide bands, like a big sky."));

    ImGui::Spacing();
    ImGui::SeparatorText(T("Dithering").c_str());
    bullet(T("The filters work in high precision; at the end every pixel is rounded to 8-bit colour (256 levels per channel). "
             "On a smooth gradient plain rounding can create new steps. Dithering mixes the two nearest levels in a very fine "
             "pattern, so the gradient stays smooth."));
    bullet(T("Ordered: a fine, regular pattern. Error Diffusion: spreads each rounding error to the next pixels, the smoothest "
             "and most natural result. It only acts when the picture is resized, and is not needed for pixel art."));

    ImGui::Spacing();
    ImGui::SeparatorText(T("Post-AI Conversion Settings").c_str());
    bullet(T("Preferences > Models Settings. The AI modes end with a resize of the AI result to the exact output size "
             "(for example 2.25x, or a Width x Height): the same filters, anti-ringing and linear light, chosen there. "
             "Default: Bicubic Mitchell."));

    ImGui::Spacing();
    ImGui::SeparatorText(T("Processing Unit and Thread(s)").c_str());
    bullet(T("GPU: the filter runs on the graphics card. If it fails there, that picture is resized on the CPU instead, "
             "with the same result."));
    bullet(T("CPU: Thread(s) = how many CPU cores are used. GPU: how many pictures are resized at the same time."));
    bullet(T("Split size is not needed: big pictures are split automatically."));
    ImGui::EndChild();

    const float bw = 90 * s;
    ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - bw);
    if (ImGui::Button((L2("OK", "OK") + "##filterok").c_str(), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        close = true;
    ImGui::End();
}

// ============================================================================ "Reset to Default"

void DialogEvent::DrawResetConfirm(float s)
{
    // drawn inside its own os window (DrawModal) while resetConfirmRequest is set
    ImGui::Dummy(ImVec2(320 * s, 0)); // minimum width
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 580 * s);
    ImGui::TextUnformatted(L2("MessageResetConfirm", "Clear the input / output paths and return every setting to the first-start state?").c_str());
    ImGui::PopTextWrapPos();
    const float right = std::max(ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x, ImGui::GetCursorStartPos().x + 320 * s);
    ImGui::Spacing();
    const float bw = 90 * s;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - bw * 2 - ImGui::GetStyle().ItemSpacing.x));
    if (ImGui::Button((L2("MessageResetYes", "Reset") + "##resetyes").c_str(), ImVec2(bw, 0)))
    {
        ResetToDefault();
        resetConfirmRequest = false;
    }
    ImGui::SameLine();
    if (ImGui::Button((L2("Cancel", "Cancel") + "##resetno").c_str(), ImVec2(bw, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        resetConfirmRequest = false;
}

// every value back to what a first start (no setting.ini) shows
void DialogEvent::ResetToDefault()
{
    if (processThread.joinable()) return;

    // paths
    input_str.clear();
    input_str_multi.clear();
    output_str.clear();
    output_dir.clear();
    autoSetAddName.clear();
    editInput[0] = 0;
    editOutput[0] = 0;

    // input / output formats
    inputFileExt = DefaultInputExtList;
    CopyStr(editExtList, sizeof(editExtList), ExtListDisplay());
    outExtIndex = 0; // .png
    outputExt = ".png";
    SetQuality(true);

    // conversion
    radioMode = 0;  // Denoise & Scale
    radioNoise = 0;
    radioScale = 0; // <Scale Rate>
    SetScaleRatioText("1.00");
    editScaleWidth[0] = 0;
    editScaleHeight[0] = 0;
    SetScaleWHText("");

    // model / device / speed
    comboModel = 0;
    for (size_t i = 0; i < models.size(); i++)
        if (models[i].type == FallbackModelType) comboModel = (int)i;
    for (size_t i = 0; i < models.size(); i++)
        if (models[i].type == DefaultModelType) comboModel = (int)i;
    modelType = comboModel;
    process = "gpu";
    gpu_no = -1;
    comboCrop[0] = 0;
    SetCropSizeList("");
    CopyStr(comboCrop, sizeof(comboCrop), "0");
    crop_size = 0;
    CopyStr(comboBatch, sizeof(comboBatch), "2");
    batch_size = 2;

    // app setting
    isOutputNoOverwrite = false;
    tInputDirFix.clear();
    tOutputDirFix.clear();
    useCustomDirs = false;
    syncgap = 3;
    vramPercent = 60;
    ramPercent = 60;
    nonAiFilter = DefaultNonAiFilter;
    lanczosTaps = 3;
    jincTaps = 3;
    nonAiAR = 0;
    nonAiLinear = false;
    postFilter = 0;
    postAR = 0;
    postLinear = false;
    preDeband = 0;
    postDither = 0;
    nonAiDeband = 0;
    nonAiDither = 0;

    // the ui language is kept (not part of the reset); the folders the explorer remembered are forgotten
    lastBrowseIn.clear();
    lastBrowseOut.clear();
    fileBrowser.prefs = FileBrowser::Prefs(); // explorer: sort by name, A to Z

    // log / progress
    logMessage.clear();
    progressNow = progressMax = 0;

    FixModeForModel();
    SaveIni(true); // setting.ini now holds the defaults
}
