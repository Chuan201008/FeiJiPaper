// scene.h - mpkg 场景模型（project.json + scene.json 解析结果）
#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdint>

// 可见性规则（把 scene.json 里五花八门的 visible 绑定归一成可求值的形式）
struct VisRule {
    enum Kind { Always = 0, Never, BoolProp, CondProp, Literal, TimeWindow };
    Kind kind = Always;
    std::string prop;   // BoolProp / CondProp 用的属性名
    std::string cond;   // CondProp 的条件值
    bool value = true;  // Literal 的值
    // TimeWindow：WE 脚本按 engine.timeOfDay 控制显隐（visibleStart..visibleEnd 小时，可跨午夜）
    float tStart = 0, tEnd = 24;
    bool tEnabled = true;   // isEnabled：false 时按 reverseMode 决定常显/常隐
    bool tReverse = false;
};

struct MpkgLayer {
    std::string name;
    std::string model;
    int id = 0;
    int parentId = 0;
    int parent = -1;

    // 原始变换（父相对）
    float ox = 0, oy = 0;
    float w = 0, h = 0;
    float sx = 1, sy = 1;
    float rot = 0;       // 弧度，Z 轴
    float alpha = 1.0f;
    float cr = 1, cg = 1, cb = 1;

    // 解析后的绝对中心点（场景像素坐标，原点左上，y 向下）
    float ax = 0, ay = 0;

    std::string tex;      // 材质贴图名（不含 .tex）
    int texSlot = -1;     // 在 MpkgScene::textures 里的下标

    bool hasLut = false;
    std::string lut[4];   // 晨/昼/暮/夜
    float mult[4] = {1, 1, 1, 1};
    float tc = 0;

    VisRule vis;

    // projectlayer + color_grading：全屏后期调色叠层（如「黄昏」「夜晚」）
    bool grade = false;
    std::string gradeProp;       // 效果 pass 绑定的用户开关（如 newproperty6 时间变化开关），空=总是生效
    bool gradeGrey = false;      // GREYSCALE combo
    float gradeChroma = 0;       // Chroma，加到 HSV 饱和度
    float gradeHue = 0;          // Hue shift（度）
    float gradeOpacity = 1;      // Opacity
    float gradeFilter[3] = {1, 1, 1};  // Color filter 乘色
};

struct MpkgPropInfo {
    std::string type;                  // combo / bool / slider / textinput / color / text / group
    std::string value;                 // 默认值（统一成字符串）
    std::vector<std::pair<std::string, std::string>> options;  // value -> label
    int index = 0;
};

class MpkgScene {
public:
    bool Load(const std::wstring& dir, std::string* err);   // dir 为解包目录（含 project.json / scene.json）

    std::string type;        // "scene" / "video"
    std::string title;
    std::string videoFile;   // type=video 时，project.json 的 file
    std::string previewFile;

    int width = 3840, height = 2160;
    float clearR = 0.46f, clearG = 0.73f, clearB = 1.0f;
    bool clearEnabled = true;

    std::vector<MpkgLayer> layers;
    std::vector<std::string> textures;                 // 去重后的贴图名（不含扩展名）
    std::map<std::string, MpkgPropInfo> props;

    // 自动识别出来的天气属性
    std::string weatherProp;
    std::vector<std::pair<std::string, std::string>> weatherOptions;  // value -> label

    // 时段（分钟数，自 00:00 起）
    bool hasTimeEffect = false;
    int tsMorning = 5 * 60 + 30;
    int tsDaytime = 7 * 60 + 30;
    int tsSunset = 17 * 60 + 30;
    int tsNight = 19 * 60 + 0;

    std::string Analyze();   // 返回一句人类可读的识别结论，同时填充 weatherProp / hasTimeEffect
    // 引擎时间（小时，0..24）：脚本时段显隐用；由宿主程序每秒刷新
    float timeHour = 0.0f;
    bool hasScriptTime = false;      // 是否有图层按 engine.timeOfDay 显隐
    bool SetTimeHour(float hour);    // 设置时刻；若可见性有变化返回 true
    void SetUserProp(const std::string& name, const std::string& value);
    std::string GetUserProp(const std::string& name) const;
    bool LayerVisible(const MpkgLayer& l) const;   // 含父级级联
    void RecomputeVisibility();                     // 刷新每个 layer 的 effective 字段

    // 每个 layer 的最终可见性（含祖先）
    std::vector<uint8_t> visible;

private:
    bool EvalVis(const VisRule& r) const;
    void ResolveTransforms();
};
