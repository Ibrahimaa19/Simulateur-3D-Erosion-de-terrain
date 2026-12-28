#ifndef GUI_HPP
#define GUI_HPP

#include "imgui.h"
#include "ReliefPlayer.hpp"
#include <glm/glm.hpp>
#include <vector>

struct GLFWwindow;
class Terrain;

enum GenMethod
{
    GEN_HEIGHTMAP = 0,
    GEN_FAULT_FORMATION = 1,
    GEN_MIDPOINT_DISPLACEMENT = 2,
    GEN_PERLIN_NOISE = 3
};

enum ThermalKernel
{
    THERMAL_KERNEL_PURE_TWO_PHASE = 0,
    THERMAL_KERNEL_BLOCKED_PURE_TWO_PHASE,
    THERMAL_KERNEL_BLOCKED_PARALLEL_PURE_TWO_PHASE,
    THERMAL_KERNEL_CHECKERBOARD_PURE_TWO_PHASE,
    THERMAL_KERNEL_BLOCKED_CHECKERBOARD_PURE_TWO_PHASE,
    THERMAL_KERNEL_CHECKERBOARD_IN_PLACE,
    THERMAL_KERNEL_CHECKERBOARD_IN_PLACE_PARALLEL
};

enum ThermalExecutionMode
{
    THERMAL_EXEC_FULL_STEP = 0,
    THERMAL_EXEC_CHUNKED
};

class Gui
{
  public:
    Gui();
    ~Gui();

    void Init(GLFWwindow* window);
    void Render(Terrain* terrain = nullptr);
    void Shutdown();

    bool showWelcomeScreen = true;
    bool showConfigScreen = false;

    enum class Model { None, Thermomechanical, Talus };
    enum class Playback { Ready, Running, Paused, Stopped };

    Model model = Model::None;
    ReliefPlayer relief;
    Playback talusState = Playback::Ready;
    Playback playback() const;
    void togglePause();
    void resetPlayback();
    void DrawSimulationPanel(Terrain& terrain);
    void DrawTalusSettings();

    // Le talus modifie directement le terrain. Conserver une copie uniquement pendant cet essai.
    std::vector<float> initialHeights;
    bool focusSettings = false;
    bool startGeneration = false;
    bool restoreTerrain = false;

    int selectedMethod = GEN_HEIGHTMAP;
    int selectedImage = 0;

    int faultWidth = 1024;
    int faultHeight = 1024;
    int faultIterations = 500;
    float faultMinHeight = 0.0f;
    float faultMaxHeight = 255.0f;
    bool faultUseFilter = true;
    float faultFilter = 0.5f;

    int midpointSize = 1025;
    float midpointRoughness = 1.0f;
    float midpointMinHeight = 0.0f;
    float midpointMaxHeight = 255.0f;

    int perlinWidth = 1024;
    int perlinHeight = 1024;
    float perlinMinHeight = 0.0f;
    float perlinMaxHeight = 255.0f;
    float perlinFrequency = 0.005f;
    int perlinOctaves = 4;
    float perlinPersistence = 0.5f;
    float perlinLacunarity = 2.0f;

    float timeSpeed = 1.0f;

    float verticalScale = 1.0f;
    float terrainColor[3] = {0.3f, 0.5f, 0.3f};

    int thermalCurrentStep = 0;
    int thermalCellsModified = 0;

    float talusAngle = 30.0f;
    float thermalK = 0.5f;

    int thermalKernel = THERMAL_KERNEL_BLOCKED_PURE_TWO_PHASE;
    int thermalExecutionMode = THERMAL_EXEC_CHUNKED;
    int thermalChunkBudgetCells = 8000;
    int thermalChunkBudgetBlocks = 8;
    bool thermalUseFourNeighbors = false;

    float renderSunAzimuth = -35.0f;
    float renderSunElevation = 50.0f;
    float renderFogStart = 850.0f;
    float renderFogEnd = 2400.0f;
    float renderTintStrength = 0.46f;
    float renderExposure = 1.0f;
    float renderSkyColor[3] = {0.58f, 0.68f, 0.74f};
    float renderFogColor[3] = {0.58f, 0.68f, 0.74f};

    int hydroIterations = 50000;
    float rainAmount = 1.0f;
    float evaporationRate = 0.5f;

    glm::vec3 cameraPos = glm::vec3(0.0f);
};

#endif
