// scene.cpp
#include "scene.h"
#include "json.h"
#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <functional>
#include <cstdlib>
#include <cmath>
#include <algorithm>

namespace {

bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > (LONGLONG)64 * 1024 * 1024) {
        CloseHandle(f);
        return false;
    }
    out.resize((size_t)sz.QuadPart);
    size_t done = 0;
    bool ok = true;
    while (done < out.size()) {
        DWORD got = 0;
        DWORD want = (DWORD)((out.size() - done) > 0x1000000u ? 0x1000000u : (out.size() - done));
        if (!ReadFile(f, out.data() + done, want, &got, nullptr) || got == 0) { ok = false; break; }
        done += got;
    }
    CloseHandle(f);
    return ok;
}

std::wstring Join(const std::wstring& a, const std::string& b) {
    std::wstring w;
    int n = MultiByteToWideChar(CP_UTF8, 0, b.c_str(), (int)b.size(), nullptr, 0);
    w.resize((size_t)n);
    if (n) MultiByteToWideChar(CP_UTF8, 0, b.c_str(), (int)b.size(), &w[0], n);
    std::wstring p = a;
    if (!p.empty() && p.back() != L'\\' && p.back() != L'/') p += L'\\';
    for (auto& c : w) if (c == L'/') c = L'\\';
    return p + w;
}

std::string ToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

float ParseFloat(const std::string& s, float def = 0) {
    if (s.empty()) return def;
    return (float)atof(s.c_str());
}

void ParseVec2(const std::string& s, float& a, float& b) {
    a = b = 0;
    if (s.empty()) return;
    if (sscanf_s(s.c_str(), "%f %f", &a, &b) < 1) { a = b = 0; }
}

void ParseVec3(const std::string& s, float& a, float& b, float& c, float da = 1, float db = 1, float dc = 1) {
    a = da; b = db; c = dc;
    if (s.empty()) return;
    if (sscanf_s(s.c_str(), "%f %f %f", &a, &b, &c) < 1) { a = da; b = db; c = dc; }
}

// 绑定值：可能是纯值，也可能是 {"user":..., "value":X} / {"script":..., "value":X}
const JValue* BindingValue(const JValue& v) {
    if (v.IsObj()) {
        const JValue* p = v.FindCI("value");
        if (p) return p;
    }
    return &v;
}

std::string BindingStr(const JValue& v) {
    const JValue* p = BindingValue(v);
    if (p) {
        if (p->IsStr()) return p->string;
        if (p->IsNum()) { char b[64]; snprintf(b, sizeof(b), "%g", p->number); return b; }
        if (p->IsBool()) return p->boolean ? "true" : "false";
    }
    return std::string();
}

VisRule ParseVis(const JValue& v) {
    VisRule r;
    if (v.IsNull()) return r;
    if (v.IsBool()) { r.kind = VisRule::Literal; r.value = v.boolean; return r; }
    if (v.IsNum()) { r.kind = VisRule::Literal; r.value = v.number != 0; return r; }
    if (v.IsObj()) {
        const JValue* user = v.FindCI("user");
        if (user && user->IsStr()) {
            r.kind = VisRule::BoolProp;
            r.prop = user->string;
            return r;
        }
        if (user && user->IsObj()) {
            const JValue* nm = user->FindCI("name");
            const JValue* cd = user->FindCI("condition");
            if (nm && nm->IsStr() && cd) {
                r.kind = VisRule::CondProp;
                r.prop = nm->string;
                r.cond = cd->AsStr();
                return r;
            }
            if (nm && nm->IsStr()) {
                r.kind = VisRule::BoolProp;
                r.prop = nm->string;
                return r;
            }
        }
        if (v.FindCI("script")) {
            // WE 脚本绑定：识别「按时段显示」模板（visibleStart/visibleEnd/isEnabled/reverseMode）
            const JValue* sp = v.FindCI("scriptproperties");
            if (sp && sp->IsObj()) {
                const JValue* vs = sp->FindCI("visibleStart");
                const JValue* ve = sp->FindCI("visibleEnd");
                if (vs && ve) {
                    r.kind = VisRule::TimeWindow;
                    r.tStart = (float)vs->AsNum(0.0);
                    r.tEnd = (float)ve->AsNum(24.0);
                    const JValue* en = sp->FindCI("isEnabled");
                    r.tEnabled = en ? en->AsBool(true) : true;
                    const JValue* rv = sp->FindCI("reverseMode");
                    r.tReverse = rv ? rv->AsBool(false) : false;
                    return r;
                }
            }
            const JValue* val = v.FindCI("value");
            r.kind = VisRule::Literal;
            r.value = val ? val->AsBool(true) : true;
            return r;
        }
        const JValue* val = v.FindCI("value");
        if (val) { r.kind = VisRule::Literal; r.value = val->AsBool(true); return r; }
        r.kind = VisRule::Literal;
        r.value = true;
        return r;
    }
    return r;
}

std::string TrimLower(std::string s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    size_t e = s.find_last_not_of(" \t\r\n");
    if (b == std::string::npos) return std::string();
    s = s.substr(b, e - b + 1);
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

}  // namespace

bool MpkgScene::Load(const std::wstring& dir, std::string* err) {
    std::string projText, sceneText;
    if (!ReadFileUtf8(Join(dir, "project.json"), projText)) {
        if (err) *err = "缺少 project.json";
        return false;
    }
    JValue proj;
    if (!ParseJson(projText, &proj, err)) return false;

    type = proj.FindCI("type") ? proj.FindCI("type")->AsStr("scene") : "scene";
    title = proj.FindCI("title") ? proj.FindCI("title")->AsStr("") : "";
    videoFile = proj.FindCI("file") ? proj.FindCI("file")->AsStr("") : "";
    previewFile = proj.FindCI("preview") ? proj.FindCI("preview")->AsStr("") : "";

    // ---- 用户属性 ----
    const JValue* gen = proj.FindCI("general");
    const JValue* propsJson = gen ? gen->FindCI("properties") : nullptr;
    if (propsJson && propsJson->IsObj()) {
        for (const auto& kv : propsJson->object) {            MpkgPropInfo pi;
            if (kv.second.IsObj()) {
                const JValue* t = kv.second.FindCI("type");
                if (t) pi.type = t->AsStr("bool");
                const JValue* val = kv.second.FindCI("value");
                if (val) pi.value = BindingStr(*val);
                const JValue* idx = kv.second.FindCI("index");
                if (idx) pi.index = idx->AsInt(0);
                const JValue* opts = kv.second.FindCI("options");
                if (opts && opts->IsArr()) {
                    for (const auto& o : opts->array) {
                        std::string v, l;
                        if (o.IsObj()) {
                            const JValue* ov = o.FindCI("value");
                            const JValue* ol = o.FindCI("label");
                            if (ov) v = ov->AsStr("");
                            if (ol) l = ol->AsStr("");
                        }
                        pi.options.emplace_back(v, l.empty() ? v : l);
                    }
                }
            }
            props[kv.first] = pi;
        }
    }

    if (type == "video") {
        if (videoFile.empty()) {
            if (err) *err = "video 类型但 project.json 没有 file 字段";
            return false;
        }
        return true;
    }

    // ---- 场景 ----
    if (!ReadFileUtf8(Join(dir, "scene.json"), sceneText)) {
        if (err) *err = "缺少 scene.json";
        return false;
    }
    JValue scene;
    if (!ParseJson(sceneText, &scene, err)) return false;

    const JValue* g = scene.FindCI("general");
    if (g) {
        const JValue* op = g->FindCI("orthogonalprojection");
        if (op && op->IsObj()) {
            const JValue* wv = op->FindCI("width");
            const JValue* hv = op->FindCI("height");
            if (wv) width = wv->AsInt(3840);
            if (hv) height = hv->AsInt(2160);
        }
        const JValue* cc = g->FindCI("clearcolor");
        if (cc) {
            std::string s = BindingStr(*cc);
            ParseVec3(s, clearR, clearG, clearB, 0.46f, 0.73f, 1.0f);
        }
        const JValue* ce = g->FindCI("clearenabled");
        if (ce) clearEnabled = ce->AsBool(true);
    }
    if (width < 320) width = 3840;
    if (height < 240) height = 2160;

    const JValue* objs = scene.FindCI("objects");
    if (!objs || !objs->IsArr()) {
        if (err) *err = "scene.json 没有 objects";
        return false;
    }

    // 材质/模型缓存，避免重复读盘
    std::map<std::string, std::string> texCache;
    auto resolveTexture = [&](const std::string& modelPath) -> std::string {
        if (modelPath.empty()) return std::string();
        auto it = texCache.find(modelPath);
        if (it != texCache.end()) return it->second;
        std::string result;
        std::string mt;
        JValue mj;
        if (ReadFileUtf8(Join(dir, modelPath), mt) && ParseJson(mt, &mj, nullptr)) {
            const JValue* mat = mj.FindCI("material");
            if (mat && mat->IsStr()) {
                std::string matPath = mat->string;
                std::string mjt;
                JValue mjj;
                if (ReadFileUtf8(Join(dir, matPath), mjt) && ParseJson(mjt, &mjj, nullptr)) {
                    const JValue* passes = mjj.FindCI("passes");
                    if (passes && passes->IsArr() && !passes->array.empty()) {
                        const JValue* texs = passes->array[0].FindCI("textures");
                        if (texs && texs->IsArr()) {
                            for (const auto& t : texs->array) {
                                if (t.IsStr() && !t.string.empty()) { result = t.string; break; }
                            }
                        }
                    }
                }
            }
        }
        texCache[modelPath] = result;
        return result;
    };

    int index = 0;
    for (const auto& o : objs->array) {
        index++;
        if (!o.IsObj()) continue;
        MpkgLayer L;
        const JValue* v;
        if ((v = o.FindCI("name")) && v->IsStr()) L.name = v->string;
        if ((v = o.FindCI("id"))) L.id = v->AsInt(0);
        if ((v = o.FindCI("parent"))) L.parentId = v->AsInt(0);
        if ((v = o.FindCI("image")) && v->IsStr()) L.model = v->string;

        if ((v = o.FindCI("origin"))) {
            std::string s = BindingStr(*v);
            float z = 0;
            ParseVec3(s, L.ox, L.oy, z, 0, 0, 0);
        }
        if ((v = o.FindCI("size"))) {
            std::string s = BindingStr(*v);
            ParseVec2(s, L.w, L.h);
        }
        if ((v = o.FindCI("scale"))) {
            std::string s = BindingStr(*v);
            float z = 1;
            ParseVec3(s, L.sx, L.sy, z, 1, 1, 1);
        }
        if ((v = o.FindCI("angles"))) {
            std::string s = BindingStr(*v);
            float ax = 0, ay = 0, az = 0;
            ParseVec3(s, ax, ay, az, 0, 0, 0);
            L.rot = az;
        }
        if ((v = o.FindCI("alpha"))) {
            L.alpha = (float)BindingValue(*v)->AsNum(1.0);
        }
        if ((v = o.FindCI("color"))) {
            std::string s = BindingStr(*v);
            ParseVec3(s, L.cr, L.cg, L.cb, 1, 1, 1);
        }
        if ((v = o.FindCI("visible"))) {
            L.vis = ParseVis(*v);
            if (L.vis.kind == VisRule::TimeWindow) hasScriptTime = true;
        }

        // 效果：只认时间切换（LUT）
        const JValue* effs = o.FindCI("effects");
        if (effs && effs->IsArr()) {
            for (const auto& e : effs->array) {
                const JValue* file = e.FindCI("file");
                if (!file || !file->IsStr()) continue;
                if (file->string.find("color_grading") != std::string::npos) {
                    // 全屏后期调色（projectlayer 叠层）：解析 TOOLS=3 的参数
                    const JValue* passes = e.FindCI("passes");
                    if (passes && passes->IsArr() && !passes->array.empty()) {
                        const JValue& p0 = passes->array[0];
                        const JValue* csv = p0.FindCI("constantshadervalues");
                        const JValue* combos = p0.FindCI("combos");
                        L.grade = true;
                        const JValue* ev = e.FindCI("visible");
                        if (ev && ev->IsObj()) {
                            const JValue* eu = ev->FindCI("user");
                            if (eu && eu->IsStr()) L.gradeProp = eu->string;
                        }
                        if (combos) {
                            const JValue* gs = combos->FindCI("GREYSCALE");
                            if (gs && gs->AsInt(0) != 0) L.gradeGrey = true;
                        }
                        if (csv) {
                            if (const JValue* mv = csv->FindCI("Chroma")) L.gradeChroma = (float)BindingValue(*mv)->AsNum(0.0);
                            if (const JValue* mv = csv->FindCI("Hue shift")) L.gradeHue = (float)BindingValue(*mv)->AsNum(0.0);
                            if (const JValue* mv = csv->FindCI("Opacity")) L.gradeOpacity = (float)BindingValue(*mv)->AsNum(1.0);
                            if (const JValue* mv = csv->FindCI("Color filter")) {
                                std::string s = BindingStr(*mv);
                                ParseVec3(s, L.gradeFilter[0], L.gradeFilter[1], L.gradeFilter[2], 1, 1, 1);
                            }
                        }
                    }
                    continue;
                }
                if (file->string.find("time_switching") == std::string::npos) continue;
                const JValue* passes = e.FindCI("passes");
                if (!passes || !passes->IsArr() || passes->array.empty()) continue;
                const JValue& p0 = passes->array[0];
                const JValue* csv = p0.FindCI("constantshadervalues");
                if (csv) {
                    const char* keys[4] = {"multiply1", "multiply2", "multiply3", "multiply4"};
                    for (int i = 0; i < 4; i++) {
                        const JValue* mv = csv->FindCI(keys[i]);
                        if (mv) L.mult[i] = (float)BindingValue(*mv)->AsNum(1.0);
                    }
                    const JValue* tc = csv->FindCI("tc");
                    if (tc) L.tc = (float)BindingValue(*tc)->AsNum(0.0);
                }
                const JValue* texs = p0.FindCI("textures");
                if (texs && texs->IsArr()) {
                    int slot = 0;
                    for (const auto& t : texs->array) {
                        if (slot >= 1 && slot <= 4) {
                            if (t.IsStr()) L.lut[slot - 1] = t.string;
                        }
                        slot++;
                    }
                }
                L.hasLut = true;
                hasTimeEffect = true;
            }
        }

        // 定位用空节点（有子对象但自身无贴图）必须保留，否则子对象会丢父级坐标
        L.tex = resolveTexture(L.model);
        bool drawable = !L.tex.empty() && L.w > 0 && L.h > 0 && L.alpha > 0.001f;
        if (!drawable) {
            L.tex.clear();
            L.hasLut = false;
        } else if (std::find(textures.begin(), textures.end(), L.tex) == textures.end()) {
            textures.push_back(L.tex);
        }
        layers.push_back(std::move(L));
    }

    // 父级索引解析
    std::map<int, int> idToIndex;
    for (size_t i = 0; i < layers.size(); i++) {
        if (layers[i].id) idToIndex[layers[i].id] = (int)i;
    }
    for (auto& L : layers) {
        if (L.parentId) {
            auto it = idToIndex.find(L.parentId);
            if (it != idToIndex.end() && it->second != (int)(&L - layers.data())) L.parent = it->second;
        }
    }
    ResolveTransforms();

    // 贴图槽位
    for (auto& L : layers) {
        for (size_t t = 0; t < textures.size(); t++) {
            if (textures[t] == L.tex) { L.texSlot = (int)t; break; }
        }
    }

    visible.assign(layers.size(), 1);
    RecomputeVisibility();
    return true;
}

void MpkgScene::ResolveTransforms() {
    // 父级一般只做定位节点，平移相加即可（scale 多数为 1）
    std::vector<int> state(layers.size(), 0);  // 0=未算 1=计算中 2=完成
    for (size_t i = 0; i < layers.size(); i++) {
        int cur = (int)i;
        int guard = 0;
        while (cur >= 0 && state[cur] == 0 && guard++ < 64) {
            state[cur] = 1;
            int p = layers[cur].parent;
            if (p < 0) break;
            if (state[p] == 2) break;
            cur = p;
        }
        // 自底向上补齐
        std::vector<int> chain;
        cur = (int)i;
        guard = 0;
        while (cur >= 0 && state[cur] != 2 && guard++ < 64) {
            chain.push_back(cur);
            int p = layers[cur].parent;
            cur = (state[p] == 2 || p < 0) ? -1 : p;
        }
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            MpkgLayer& L = layers[*it];
            if (L.parent >= 0 && state[L.parent] == 2) {
                L.ax = layers[L.parent].ax + L.ox;
                L.ay = layers[L.parent].ay + L.oy;
            } else {
                L.ax = L.ox;
                L.ay = L.oy;
            }
            state[*it] = 2;
        }
    }
}

bool MpkgScene::EvalVis(const VisRule& r) const {
    switch (r.kind) {
        case VisRule::Always: return true;
        case VisRule::Never: return false;
        case VisRule::Literal: return r.value;
        case VisRule::BoolProp: {
            auto it = props.find(r.prop);
            if (it == props.end()) return true;
            std::string v = TrimLower(it->second.value);
            if (v == "false" || v == "0" || v.empty()) return false;
            return true;
        }
        case VisRule::TimeWindow: {
            if (!r.tEnabled) return r.tReverse;
            float t = timeHour;
            if (r.tStart < r.tEnd) return t >= r.tStart && t < r.tEnd;
            return t >= r.tStart || t < r.tEnd;   // 跨午夜
        }
        case VisRule::CondProp: {
            auto it = props.find(r.prop);
            if (it == props.end()) return false;
            std::string cur = TrimLower(it->second.value);
            std::string want = TrimLower(r.cond);
            if (cur == want) return true;
            // 数字比较（"1" vs "1.0"）
            char* e1 = nullptr;
            char* e2 = nullptr;
            double a = strtod(cur.c_str(), &e1);
            double b = strtod(want.c_str(), &e2);
            if (e1 && e2 && *e1 == 0 && *e2 == 0) return fabs(a - b) < 0.0001;
            return false;
        }
    }
    return true;
}

void MpkgScene::RecomputeVisibility() {
    if (visible.size() != layers.size()) visible.assign(layers.size(), 1);
    std::vector<int> state(layers.size(), 0);
    std::function<bool(int)> calc = [&](int i) -> bool {
        if (state[i] == 2) return visible[i] != 0;
        if (state[i] == 1) return true;   // 环，按可见处理
        state[i] = 1;
        bool self = EvalVis(layers[i].vis);
        bool up = true;
        if (layers[i].parent >= 0) up = calc(layers[i].parent);
        state[i] = 2;
        visible[i] = (self && up) ? 1 : 0;
        return visible[i] != 0;
    };
    for (size_t i = 0; i < layers.size(); i++) calc((int)i);
}

bool MpkgScene::SetTimeHour(float hour) {
    while (hour < 0) hour += 24.0f;
    while (hour >= 24.0f) hour -= 24.0f;
    std::vector<uint8_t> old = visible;
    bool changed = fabsf(hour - timeHour) > 1e-6f;
    timeHour = hour;
    if (!hasScriptTime || !changed) return false;
    RecomputeVisibility();
    return old != visible;
}

bool MpkgScene::LayerVisible(const MpkgLayer& l) const {
    int idx = (int)(&l - layers.data());
    if (idx < 0 || idx >= (int)visible.size()) return true;
    return visible[idx] != 0;
}

void MpkgScene::SetUserProp(const std::string& name, const std::string& value) {
    auto it = props.find(name);
    if (it != props.end()) it->second.value = value;
    RecomputeVisibility();
}

std::string MpkgScene::GetUserProp(const std::string& name) const {
    auto it = props.find(name);
    return it == props.end() ? std::string() : it->second.value;
}

static int ParseClock(const std::string& s, int def) {
    int h = 0, m = 0;
    int n = sscanf_s(s.c_str(), "%d:%d", &h, &m);
    if (n < 1) return def;
    if (h < 0 || h > 23) return def;
    if (m < 0 || m > 59) m = 0;
    return h * 60 + m;
}

std::string MpkgScene::Analyze() {
    // 时段阈值：优先读 mpkg 自带
    if (props.count("ts_morning")) tsMorning = ParseClock(props["ts_morning"].value, tsMorning);
    if (props.count("ts_daytime")) tsDaytime = ParseClock(props["ts_daytime"].value, tsDaytime);
    if (props.count("ts_sunset")) tsSunset = ParseClock(props["ts_sunset"].value, tsSunset);
    if (props.count("ts_night")) tsNight = ParseClock(props["ts_night"].value, tsNight);

    // 天气属性：被最多图层以 condition 绑定的 combo
    std::map<std::string, int> count;
    for (const auto& L : layers) {
        if (L.vis.kind == VisRule::CondProp) count[L.vis.prop]++;
    }
    int best = 0;
    for (const auto& kv : count) {
        auto it = props.find(kv.first);
        if (it == props.end()) continue;
        if (it->second.type != "combo" || it->second.options.size() < 2) continue;
        if (kv.second > best) {
            best = kv.second;
            weatherProp = kv.first;
        }
    }
    if (!weatherProp.empty()) {
        weatherOptions = props[weatherProp].options;
        // combo 的 value 是数字字符串，转成选项值字符串形式
        std::string cur = props[weatherProp].value;
        for (auto& o : weatherOptions) {
            char b[64];
            snprintf(b, sizeof(b), "%g", atof(o.first.c_str()));
            if (!o.first.empty() && (o.first[0] >= '0' && o.first[0] <= '9')) o.first = b;
        }
        if (!cur.empty()) {
            char b[64];
            snprintf(b, sizeof(b), "%g", atof(cur.c_str()));
            props[weatherProp].value = b;
        }
    }

    char buf[512];
    snprintf(buf, sizeof(buf),
             "type=%s  图层=%d  贴图=%d  时段LUT=%s  天气属性=%s(%d档)",
             type.c_str(), (int)layers.size(), (int)textures.size(),
             hasTimeEffect ? "有" : "无",
             weatherProp.empty() ? "无" : weatherProp.c_str(),
             weatherProp.empty() ? 0 : (int)weatherOptions.size());
    return buf;
}

