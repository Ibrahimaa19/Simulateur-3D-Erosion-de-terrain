#include "TerrainApp.hpp"
#include "RendererManager.hpp"
#include <algorithm>

void TerrainApp::setCameraSpeed(float value)
{
    mCameraSpeed = value;
}

TerrainApp::TerrainApp(unsigned int seed)
    : mWindow(nullptr), mScreenWidth(1224), mScreenHeight(868), mLastX(mScreenWidth / 2.0f),
      mLastY(mScreenHeight / 2.0f), mFirstMouse(true), mMouseSensitivity(0.1f), mCameraSpeed(5.0f),
      thermalEnabled(false), thermalStarted(false), hydraulicEnabled(false), hydraulicStarted(false), mShowMenu(true)
{
    std::srand(seed);
}

TerrainApp::~TerrainApp()
{
    if (mGenerationFuture.valid()) mGenerationFuture.wait();
    mGui.relief.reset();
    mGui.Shutdown();
    mRenderer.reset();
    if (mReliefMap) glDeleteTextures(1, &mReliefMap);
    if (mVAO)
        glDeleteVertexArrays(1, &mVAO);
    if (mVBO)
        glDeleteBuffers(1, &mVBO);
    if (mIBO)
        glDeleteBuffers(1, &mIBO);

    mShader.reset();

    if (mWindow)
        glfwDestroyWindow(mWindow);

    glfwTerminate();
}

bool TerrainApp::Init()
{
    if (!InitWindow())
        return false;
    InitCallbacks();
    InitScene();
    InitCamera();

    mGui.Init(mWindow);

    return true;
}

bool TerrainApp::InitWindow()
{
    if (!glfwInit())
        return false;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    mWindow = glfwCreateWindow(mScreenWidth, mScreenHeight, "Height Map", nullptr, nullptr);
    if (!mWindow)
        return false;
    glfwMakeContextCurrent(mWindow);

    glewInit();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);

    return true;
}

void TerrainApp::InitCallbacks()
{
    glfwSetWindowUserPointer(mWindow, this);

    glfwSetFramebufferSizeCallback(mWindow, FramebufferCallback);
    glfwSetCursorPosCallback(mWindow, MouseCallback);
    glfwSetKeyCallback(mWindow, KeyCallback);
    glfwSetScrollCallback(mWindow, ScrollCallback);

    if (mShowMenu)
    {
        glfwSetInputMode(mWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }
    else
    {
        glfwSetInputMode(mWindow, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    }
}

void TerrainApp::InitCamera()
{
    mCamera.MoveTo(glm::vec3{-54.0f, 220.0f, -42.0f});
    mCamera.TurnTo(glm::vec3{0.0f, 0.0f, 0.0f});
}

void TerrainApp::InitScene()
{
    mShader = std::make_unique<Shader>("../shaders/terrain.vs", "../shaders/terrain.fs");

    mShader->Use();

    mModel = glm::mat4(1.0f);
    mView = mCamera.GetViewMatrix();
    mProjection = glm::perspective(glm::radians(45.0f), (float)mScreenWidth / (float)mScreenHeight, 0.25f, 12000.0f);
}

void TerrainApp::GenerateTerrainFromGui()
{
    mTerrain = BuildTerrainFromGuiSelection();
    FinalizeTerrainAfterBuild();
}

void TerrainApp::Run()
{
    int stepCounter = 0;

    while (!glfwWindowShouldClose(mWindow))
    {
        glClearColor(mGui.renderSkyColor[0], mGui.renderSkyColor[1], mGui.renderSkyColor[2], 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        if (mGui.startGeneration)
        {
            StartTerrainGenerationAsync();
            mGui.startGeneration = false;
            mShowMenu = true;

            mGui.showWelcomeScreen = false;
            mGui.showConfigScreen = false;

            stepCounter = 0;
            mGui.thermalCurrentStep = 0;
            mGui.thermalCellsModified = 0;
            mGui.thermalRunning = false;
            thermalEnabled = false;

            glfwSetInputMode(mWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }

        if (mGui.resetSimulation)
        {
            mGui.resetSimulation = false;
            mGui.relief.reset();
            thermalEnabled = false;
            mGui.thermalRunning = false;
            stepCounter = 0;
            mGui.thermalCurrentStep = 0;
            mGui.thermalCellsModified = 0;
            glfwSetInputMode(mWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        }

        if (mGui.showWelcomeScreen)
        {
            glfwSetInputMode(mWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            mGui.Render(nullptr);
        }
        else if (mGui.showConfigScreen)
        {
            glfwSetInputMode(mWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            mGui.Render(nullptr);
        }
        else
        {
            UpdateTerrainGeneration();
            const double now = glfwGetTime();
            mGui.relief.tick(static_cast<float>(now - mLastFrame));
            mLastFrame = now;
            if (mGui.relief.requestView && mTerrain) FrameRelief();
            RenderScene();

            mThermalErosion.setTalusAngle(mGui.talusAngle);
            mThermalErosion.setTransferRate(mGui.thermalK);

            thermalEnabled = mGui.thermalRunning && !mGui.relief.active();

            if (thermalEnabled && mTerrain)
            {
                ThermalFrameResult frameResult = AdvanceThermalErosionFrame();

                mGui.thermalCellsModified = frameResult.cellsModified;

                if (frameResult.iterationFinished)
                {
                    stepCounter++;
                    mGui.thermalCurrentStep = stepCounter;
                }
            }

            mGui.cameraPos = glm::vec3(glm::inverse(mView)[3]);
            if (mShowMenu)
            {
                mGui.Render((mIsGenerating || mPendingFinalize) ? nullptr : mTerrain.get());
            }
        }

        glfwSwapBuffers(mWindow);
        glfwPollEvents();
    }
}
void TerrainApp::RenderScene()
{
    if (!mShader || !mTerrain || !mRenderer || !mRenderer->getTexture())
        return;

    mView = mCamera.GetViewMatrix();
    glm::mat4 finalMatrix = mProjection * mView * mModel;

    mShader->SetMat4("gFinalMatrix", finalMatrix);
    mShader->SetFloat("gMaxHeight", mTerrain->getMaxHeight());
    mShader->SetFloat("gMinHeight", mTerrain->getMinHeight());
    mShader->SetVec3("gCameraPos", mCamera.GetPosition());

    const float sunAzimuth = glm::radians(mGui.renderSunAzimuth);
    const float sunElevation = glm::radians(mGui.renderSunElevation);
    const glm::vec3 sunVector =
        glm::normalize(glm::vec3(std::cos(sunElevation) * std::cos(sunAzimuth), std::sin(sunElevation),
                                 std::cos(sunElevation) * std::sin(sunAzimuth)));

    mShader->SetVec3("gLightDirection", -sunVector);
    mShader->SetVec3("gFogColor", glm::vec3(mGui.renderFogColor[0], mGui.renderFogColor[1], mGui.renderFogColor[2]));
    mShader->SetFloat("gFogStart", mGui.renderFogStart);
    mShader->SetFloat("gFogEnd", mGui.renderFogEnd);
    mShader->SetFloat("gTintStrength", mGui.renderTintStrength);
    mShader->SetFloat("gExposure", mGui.renderExposure);

    for (int i = 0; i < 4; i++)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, mRenderer->getTexture()->getTextureId(i));
    }

    mShader->SetInt("terrainTexture0", 0);
    mShader->SetInt("terrainTexture1", 1);
    mShader->SetInt("terrainTexture2", 2);
    mShader->SetInt("terrainTexture3", 3);

    BindRelief();
    glBindVertexArray(mVAO);
    mRenderer->renderLod(mCamera.GetPosition(), mProjection, mView);
}

void TerrainApp::KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    TerrainApp* app = (TerrainApp*)glfwGetWindowUserPointer(window);
    if (!app)
        return;

    if (!app->mGui.showWelcomeScreen && !app->mGui.showConfigScreen)
    {
        if (action == GLFW_PRESS)
        {
            if (key == GLFW_KEY_M || key == GLFW_KEY_SEMICOLON)
            {
                app->mShowMenu = !app->mShowMenu;
                if (app->mShowMenu)
                {
                    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                }
                else
                {
                    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                    app->mFirstMouse = true;
                }
                return;
            }
        }
    }

    if (action == GLFW_PRESS || action == GLFW_REPEAT)
    {
        switch (key)
        {
        case GLFW_KEY_ESCAPE:
            glfwSetWindowShouldClose(window, GLFW_TRUE);
            break;
        case GLFW_KEY_W:
            app->mCamera.Move(app->mCamera.GetForward(), app->mCameraSpeed);
            break;
        case GLFW_KEY_S:
            app->mCamera.Move(-app->mCamera.GetForward(), app->mCameraSpeed);
            break;
        case GLFW_KEY_D:
            app->mCamera.Move(app->mCamera.GetRight(), app->mCameraSpeed);
            break;
        case GLFW_KEY_A:
            app->mCamera.Move(-app->mCamera.GetRight(), app->mCameraSpeed);
            break;
        case GLFW_KEY_Q:
            app->mCamera.Move(app->mCamera.GetUp(), app->mCameraSpeed);
            break;
        case GLFW_KEY_E:
            app->mCamera.Move(-app->mCamera.GetUp(), app->mCameraSpeed);
            break;
        case GLFW_KEY_P:
        {
            static bool state{false};
            state = !state;
            if (state)
                glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            else
                glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            break;
        }

        case GLFW_KEY_F:
        {
            if (app->mGui.relief.active() || !app->mTerrain) break;
            app->mGui.erosionModel = 1;
            app->thermalEnabled = !app->thermalEnabled;
            app->mGui.thermalRunning = app->thermalEnabled;

            if (app->thermalEnabled)
            {
                std::cout << "Thermal erosion STARTED" << std::endl;
            }
            else
            {
                std::cout << "Thermal erosion PAUSED" << std::endl;
            }
            break;
        }
        }
    }
}

void TerrainApp::MouseCallback(GLFWwindow* window, double xpos, double ypos)
{
    TerrainApp* app = (TerrainApp*)glfwGetWindowUserPointer(window);
    if (!app)
        return;

    if (app->mShowMenu || app->mGui.showWelcomeScreen || app->mGui.showConfigScreen)
        return;

    if (app->mFirstMouse)
    {
        app->mLastX = (float)xpos;
        app->mLastY = (float)ypos;
        app->mFirstMouse = false;
    }

    float xoffset = float(xpos - app->mLastX);
    float yoffset = float(ypos - app->mLastY);

    app->mLastX = (float)xpos;
    app->mLastY = (float)ypos;

    xoffset *= app->mMouseSensitivity;
    yoffset *= app->mMouseSensitivity;

    app->mCamera.Yaw(xoffset);
    app->mCamera.Pitch(yoffset);
}

void TerrainApp::ScrollCallback(GLFWwindow* window, double xoffset, double yoffset)
{
    TerrainApp* app = (TerrainApp*)glfwGetWindowUserPointer(window);
    if (!app)
        return;

    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse)
        return;

    app->mCamera.Move(app->mCamera.GetForward(), (float)yoffset);
}

void TerrainApp::FramebufferCallback(GLFWwindow* window, int width, int height)
{
    TerrainApp* app = (TerrainApp*)glfwGetWindowUserPointer(window);
    if (!app)
        return;

    app->mScreenWidth = width;
    app->mScreenHeight = height;

    glViewport(0, 0, width, height);
    app->mProjection = glm::perspective(glm::radians(45.0f), (float)width / (float)height, 0.25f, 12000.0f);

    app->mLastX = width / 2.0f;
    app->mLastY = height / 2.0f;
};

std::unique_ptr<Terrain> TerrainApp::BuildTerrainFromGuiSelection()
{
    std::string nomMethode = "Inconnue";

    if (mGui.selectedMethod == GEN_HEIGHTMAP)
        nomMethode = "Image (Heightmap)";
    else if (mGui.selectedMethod == GEN_FAULT_FORMATION)
        nomMethode = "Faille (Fault Formation)";
    else if (mGui.selectedMethod == GEN_MIDPOINT_DISPLACEMENT)
        nomMethode = "Deplacement (Midpoint)";
    else if (mGui.selectedMethod == GEN_PERLIN_NOISE)
        nomMethode = "Perlin Noise";

    std::cout << "Generation via GUI... Methode: " << nomMethode << std::endl;

    if (mGui.selectedMethod == GEN_HEIGHTMAP)
    {
        auto terrain = std::make_unique<Terrain>();

        const char* path = "../src/heightmap/helbert_heightmap.png";

        if (mGui.selectedImage == 0)
            path = "../src/heightmap/canyon_heightmap.png";
        else if (mGui.selectedImage == 1)
            path = "../src/heightmap/fuji_heightmap.png";
        else if (mGui.selectedImage == 2)
            path = "../src/heightmap/paris_heightmap.png";
        else if (mGui.selectedImage == 3)
            path = "../src/heightmap/helbert_heightmap.png";
        else if (mGui.selectedImage == 4)
            path = "../src/heightmap/sopka_heightmap.png";
        else if (mGui.selectedImage == 5)
            path = "../src/heightmap/grandCayon_heightmap.png";

        terrain->loadTerrain(path, 1.0f, 1.0f);

        return terrain;
    }
    else
    {
        if (mGui.selectedMethod == GEN_FAULT_FORMATION)
        {
            auto generator = std::make_unique<FaultFormationTerrain>();

            generator->CreateFaultFormation(mGui.faultWidth, mGui.faultHeight, mGui.faultIterations,
                                            mGui.faultMinHeight, mGui.faultMaxHeight, 1.0f, mGui.faultUseFilter,
                                            mGui.faultFilter);

            return generator;
        }
        else if (mGui.selectedMethod == GEN_MIDPOINT_DISPLACEMENT)
        {
            auto generator = std::make_unique<MidpointDisplacement>();

            generator->CreateMidpointDisplacement(mGui.midpointSize, mGui.midpointMinHeight, mGui.midpointMaxHeight,
                                                  1.0f, mGui.midpointRoughness);

            return generator;
        }
        else if (mGui.selectedMethod == GEN_PERLIN_NOISE)
        {
            auto generator = std::make_unique<PerlinNoiseTerrain>();

            generator->CreatePerlinNoise(mGui.perlinWidth, mGui.perlinHeight, mGui.perlinMinHeight,
                                         mGui.perlinMaxHeight, 1.0f, mGui.perlinFrequency, mGui.perlinOctaves,
                                         mGui.perlinPersistence, mGui.perlinLacunarity);

            return generator;
        }
    }

    return nullptr;
}

void TerrainApp::FinalizeTerrainAfterBuild()
{
    mShader = std::make_unique<Shader>("../shaders/terrain.vs", "../shaders/terrain.fs");
    mShader->Use();

    if (!mTerrain)
        return;

    setCameraSpeed(5.0f);
    FrameRelief();
    if (mGui.autoRelief)
    {
        mGui.autoRelief = false;
        mGui.focusRelief = true;
        mGui.erosionModel = 0;
        mGui.relief.start(*mTerrain);
    }

    mRenderer = std::make_unique<RendererManager>(mTerrain.get());
    mRenderer->initTexture();
    mRenderer->setupTerrainLod(mVAO, mVBO, mIBO);
    mThermalErosion.loadTerrainInfo(*mTerrain);
    mGui.thermalCurrentStep = 0;
    mGui.thermalCellsModified = 0;
    mGui.thermalRunning = false;
    thermalEnabled = false;
}

void TerrainApp::StartTerrainGenerationAsync()
{
    if (mIsGenerating)
        return;

    mGui.relief.reset();
    mRenderer.reset();
    mTerrain.reset();
    mIsGenerating = true;
    mPendingFinalize = false;

    mGenerationFuture = std::async(std::launch::async,
                                   [this]()
                                   {
                                       auto generatedTerrain = BuildTerrainFromGuiSelection();

                                       {
                                           std::lock_guard<std::mutex> lock(mGenerationMutex);
                                           mPendingTerrain = std::move(generatedTerrain);
                                       }

                                       mIsGenerating = false;
                                       mPendingFinalize = true;
                                   });
}

void TerrainApp::UpdateTerrainGeneration()
{
    if (!mPendingFinalize || mIsGenerating)
        return;

    if (mGenerationFuture.valid())
    {
        mGenerationFuture.get();
    }

    {
        std::lock_guard<std::mutex> lock(mGenerationMutex);
        mTerrain = std::move(mPendingTerrain);
    }

    if (mTerrain)
    {
        FinalizeTerrainAfterBuild();
    }

    mPendingFinalize = false;
}

TerrainApp::ThermalFrameResult TerrainApp::AdvanceThermalErosionFrame()
{
    ThermalFrameResult result{};

    if (!mTerrain)
    {
        return result;
    }

    if (mGui.thermalUseFourNeighbors)
    {
        mThermalErosion.useFourNeighbors();
    }
    else
    {
        mThermalErosion.useEightNeighbors();
    }

    const bool chunked = (mGui.thermalExecutionMode == THERMAL_EXEC_CHUNKED);

    switch (mGui.thermalKernel)
    {
    case THERMAL_KERNEL_PURE_TWO_PHASE:
        result.cellsModified = chunked ? mThermalErosion.stepPureTwoPhaseChunk(mGui.thermalChunkBudgetCells)
                                       : mThermalErosion.stepPureTwoPhase();
        break;

    case THERMAL_KERNEL_BLOCKED_PURE_TWO_PHASE:
        result.cellsModified = chunked ? mThermalErosion.stepBlockedPureTwoPhaseChunk(mGui.thermalChunkBudgetBlocks)
                                       : mThermalErosion.stepBlockedPureTwoPhase();
        break;

    case THERMAL_KERNEL_BLOCKED_PARALLEL_PURE_TWO_PHASE:
        result.cellsModified = chunked
                                   ? mThermalErosion.stepBlockedParallelPureTwoPhaseChunk(mGui.thermalChunkBudgetBlocks)
                                   : mThermalErosion.stepBlockedParallelPureTwoPhase();
        break;

    case THERMAL_KERNEL_CHECKERBOARD_PURE_TWO_PHASE:
        result.cellsModified = chunked ? mThermalErosion.stepCheckerboardPureTwoPhaseChunk(mGui.thermalChunkBudgetCells)
                                       : mThermalErosion.stepCheckerboardPureTwoPhase();
        break;

    case THERMAL_KERNEL_BLOCKED_CHECKERBOARD_PURE_TWO_PHASE:
        result.cellsModified =
            chunked ? mThermalErosion.stepBlockedCheckerboardPureTwoPhaseChunk(mGui.thermalChunkBudgetBlocks)
                    : mThermalErosion.stepBlockedCheckerboardPureTwoPhase();
        break;

    case THERMAL_KERNEL_CHECKERBOARD_IN_PLACE:
        result.cellsModified = chunked ? mThermalErosion.stepCheckerboardInPlaceChunk(mGui.thermalChunkBudgetCells)
                                       : mThermalErosion.stepCheckerboardInPlace();
        break;

    case THERMAL_KERNEL_CHECKERBOARD_IN_PLACE_PARALLEL:
        result.cellsModified = chunked
                                   ? mThermalErosion.stepCheckerboardInPlaceParallelChunk(mGui.thermalChunkBudgetBlocks)
                                   : mThermalErosion.stepCheckerboardInPlaceParallel();
        break;
    }

    if (mThermalErosion.needsVisualUpdate())
    {
        mThermalErosion.commitWorkingData();
        if (mRenderer)
            mRenderer->updateVerticesGpuLod(mThermalErosion.getDirtyPatchIndices());
        mThermalErosion.clearDirtyPatchIndices();
    }

    result.iterationFinished = mThermalErosion.isIterationFinished();

    if (result.iterationFinished)
    {
        if (mRenderer)
            mRenderer->updateVerticesGpuLod(mThermalErosion.getDirtyPatchIndices());
        mThermalErosion.clearDirtyPatchIndices();
    }

    return result;
}

void TerrainApp::FrameRelief()
{
    mGui.relief.requestView = false;
    const float w = (mTerrain->getTerrainWidth() - 1) / mTerrain->getXzFactor();
    const float h = (mTerrain->getTerrainHeight() - 1) / mTerrain->getXzFactor();
    const auto& data = *mTerrain->getData();
    const auto limits = std::minmax_element(data.begin(), data.end());
    const float span = std::max({1.f, w, h, 1.65f * (*limits.second - *limits.first)}) *
                       std::max(1.0f, 1.50f * mScreenHeight / std::max(1, mScreenWidth));
    const glm::vec3 centre(0.5f * w, 0.5f * (*limits.first + *limits.second), 0.5f * h);
    mCamera.MoveTo(centre + glm::vec3(-0.74f, 0.76f, -1.32f) * span);
    mCamera.TurnTo(centre);
    mCamera.Move(mCamera.GetRight(), -0.29f * span);
    mGui.renderFogStart = std::max(850.f, 1.8f * span);
    mGui.renderFogEnd = std::max(2400.f, 3.8f * span);
    setCameraSpeed(std::clamp(span / 125.f, 0.25f, 10.f));
}

void TerrainApp::BindRelief()
{
    auto& p = mGui.relief;
    const bool show = p.active() && !p.before && p.hasSurface();
    mShader->SetBool("gRelief", show);
    mShader->SetBool("gSediment", show && p.tint);
    if (!show) return;
    glActiveTexture(GL_TEXTURE4);
    if (!mReliefMap) glGenTextures(1, &mReliefMap);
    glBindTexture(GL_TEXTURE_2D, mReliefMap);
    if (mMapWidth != p.width() || mMapHeight != p.height())
    {
        mMapWidth = p.width();
        mMapHeight = p.height();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, mMapWidth, mMapHeight, 0, GL_RG, GL_FLOAT, nullptr);
    }
    if (p.takeDirty())
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, mMapWidth, mMapHeight, GL_RG, GL_FLOAT, p.pixels().data());
    mShader->SetInt("gChanges", 4);
    mShader->SetFloat("gScale", mTerrain->getXzFactor());
    mShader->SetFloat("gStride", static_cast<float>(p.stride()));
    glActiveTexture(GL_TEXTURE0);
}
