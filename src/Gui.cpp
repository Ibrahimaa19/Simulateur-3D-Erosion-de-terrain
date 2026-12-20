#include "Gui.hpp"
#include "Terrain.hpp"

#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <cstdio>
#include <algorithm>

static void HelpMarker(const char* desc)
{
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
        ImGui::TextUnformatted(desc);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

Gui::Gui() {}

Gui::~Gui()
{
    Shutdown();
}

void Gui::Init(GLFWwindow* window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    (void)io;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 5.0f;
    style.FrameRounding = 4.0f;

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");
}

void Gui::Render(Terrain* terrain)
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    ImGuiIO& io = ImGui::GetIO();

    // ============================================================
    // ÉTAPE 1 : ECRAN D'ACCUEIL
    // ============================================================
    if (showWelcomeScreen)
    {
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

        ImGui::Begin("Welcome", nullptr, window_flags);

        float windowWidth = ImGui::GetWindowSize().x;
        float windowHeight = ImGui::GetWindowSize().y;

        ImGui::SetCursorPosY(windowHeight * 0.3f);
        ImGui::SetWindowFontScale(3.0f);
        const char* title = "SIMULATEUR D'EROSION 3D";
        float textWidth = ImGui::CalcTextSize(title).x;
        ImGui::SetCursorPosX((windowWidth - textWidth) * 0.5f);
        ImGui::TextColored(ImVec4(0.2f, 0.6f, 1.0f, 1.0f), "%s", title);

        ImGui::SetWindowFontScale(1.5f);
        const char* subtitle = "Projet M1 CHPS";
        textWidth = ImGui::CalcTextSize(subtitle).x;
        ImGui::SetCursorPosX((windowWidth - textWidth) * 0.5f);
        ImGui::Text("%s", subtitle);

        ImGui::SetCursorPosY(windowHeight * 0.6f);
        const char* btnText = "COMMENCER";
        float btnWidth = 300.0f;
        float btnHeight = 60.0f;
        ImGui::SetCursorPosX((windowWidth - btnWidth) * 0.5f);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.7f, 0.2f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.8f, 0.3f, 1.0f));

        if (ImGui::Button(btnText, ImVec2(btnWidth, btnHeight)))
        {
            showWelcomeScreen = false;
            showConfigScreen = true;
        }

        ImGui::PopStyleColor(2);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::End();
    }
    // ============================================================
    // ÉTAPE 2 : MENU DE CONFIGURATION
    // ============================================================
    else if (showConfigScreen)
    {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                                ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(500, 550));

        ImGui::Begin("Configuration du Terrain", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);

        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.0f, 1.0f), "1. Choisissez une methode de generation :");

        const char* items[] = {"Image (Heightmap)", "Faille (Fault Formation)", "Deplacement (Midpoint)",
                               "Perlin Noise"};
        ImGui::Combo("##Method", &selectedMethod, items, IM_ARRAYSIZE(items));

        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "2. Parametres :");
        ImGui::Spacing();

        if (selectedMethod == GEN_HEIGHTMAP)
        {
            ImGui::Text("Chargement depuis un fichier image PNG.");
            const char* imgItems[] = {"canyon_heightmap.png",  "fuji_heightmap.png",  "paris_heightmap.png",
                                      "helbert_heightmap.png", "sopka_heightmap.png", "grandCayon_heightmap.png"};
            ImGui::Combo("Fichier Source", &selectedImage, imgItems, 6);
        }
        else if (selectedMethod == GEN_FAULT_FORMATION)
        {
            ImGui::Text("Generation procedurale par failles.");
            ImGui::InputInt("Largeur (X)", &faultWidth);
            ImGui::InputInt("Hauteur (Z)", &faultHeight);
            ImGui::InputInt("Iterations", &faultIterations, 10, 100);
            ImGui::DragFloatRange2("Hauteur Min/Max", &faultMinHeight, &faultMaxHeight, 1.0f, 0.0f, 500.0f);

            ImGui::Checkbox("Appliquer Filtre Lissage", &faultUseFilter);
            if (faultUseFilter)
            {
                ImGui::SliderFloat("Intensite Filtre", &faultFilter, 0.0f, 1.0f);
            }
        }
        else if (selectedMethod == GEN_MIDPOINT_DISPLACEMENT)
        {
            ImGui::Text("Generation fractale");
            ImGui::InputInt("Taille (2^n + 1)", &midpointSize);
            HelpMarker("La taille doit etre une puissance de 2 plus 1 (ex: 129, 257, 513, 1025).");

            ImGui::SliderFloat("Rugosite (Roughness)", &midpointRoughness, 0.0f, 2.0f);
            ImGui::DragFloatRange2("Hauteur Min/Max", &midpointMinHeight, &midpointMaxHeight, 1.0f, 0.0f, 500.0f);
        }
        else if (selectedMethod == GEN_PERLIN_NOISE)
        {
            ImGui::Text("Generation procedurale par Bruit de Perlin.");
            ImGui::InputInt("Largeur (X)", &perlinWidth);
            ImGui::InputInt("Hauteur (Z)", &perlinHeight);
            ImGui::DragFloatRange2("Hauteur Min/Max", &perlinMinHeight, &perlinMaxHeight, 1.0f, 0.0f, 500.0f);
            ImGui::Separator();
            ImGui::Text("Reglages du Bruit :");
            ImGui::SliderFloat("Frequence", &perlinFrequency, 0.001f, 0.1f, "%.4f");
            ImGui::SliderInt("Octaves", &perlinOctaves, 1, 10);
            ImGui::SliderFloat("Persistance", &perlinPersistence, 0.1f, 1.5f);
            ImGui::SliderFloat("Lacunarite", &perlinLacunarity, 1.0f, 5.0f);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        float windowWidth = ImGui::GetWindowSize().x;
        ImGui::SetCursorPosX((windowWidth - 450) * 0.5f);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.6f, 0.8f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.0f, 0.7f, 0.9f, 1.0f));

        const bool valid = selectedMethod == GEN_HEIGHTMAP ||
            (selectedMethod == GEN_FAULT_FORMATION && faultWidth > 1 && faultHeight > 1 && faultIterations > 0) ||
            (selectedMethod == GEN_PERLIN_NOISE && perlinWidth > 1 && perlinHeight > 1) ||
            (selectedMethod == GEN_MIDPOINT_DISPLACEMENT && midpointSize >= 3 &&
             ((midpointSize - 1) & (midpointSize - 2)) == 0);
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("GENERER LE TERRAIN", ImVec2(200, 50)))
        {
            erosionModel = 0;
            focusRelief = true;
            autoRelief = false;
            startGeneration = true;
            showConfigScreen = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("GENERER + SIMULER", ImVec2(242, 50)))
        {
            startGeneration = autoRelief = true;
            showConfigScreen = false;
        }
        ImGui::EndDisabled();
        if (!valid) ImGui::TextWrapped("Verifie les dimensions et le nombre d'iterations.");
        ImGui::PopStyleColor(2);

        ImGui::End();
    }
    // ============================================================
    // ÉTAPE 3 : INTERFACE DE SIMULATION
    // ============================================================
    else
    {
        ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(374, std::min(500.0f, io.DisplaySize.y - 32.0f)), ImGuiCond_Appearing);
        ImGui::Begin("Contrôle du terrain###Controle Simulation", nullptr);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.2f, 0.2f, 1.0f));
        ImGui::BeginDisabled(!terrain);
        if (ImGui::Button("<- Retour au Menu", ImVec2(-1, 30)))
        {
            resetSimulation = true;
            showConfigScreen = true;
        }
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
        ImGui::Separator();

        if (ImGui::BeginTabBar("MyTabBar"))
        {
            if (ImGui::BeginTabItem("Simulation", nullptr, focusRelief ? ImGuiTabItemFlags_SetSelected : 0))
            {
                focusRelief = false;
                ImGui::Spacing();
                const char* models[] = {"Thermomécanique", "Talus classique"};
                ImGui::BeginDisabled(relief.active() || thermalRunning || !terrain);
                ImGui::Combo("Modèle", &erosionModel, models, IM_ARRAYSIZE(models));
                ImGui::EndDisabled();
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && (relief.active() || thermalRunning))
                    ImGui::SetTooltip("Restaure le terrain ou mets le talus en pause pour changer de modèle.");
                if (!erosionModel)
                    DrawReliefPanel(terrain);
                else if (terrain && ImGui::CollapsingHeader("Redistribution des pentes", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    ImGui::SliderFloat("Angle Talus", &talusAngle, 0.0f, 90.0f, "%.1f deg");
                    ImGui::SliderFloat("Taux de transfert", &thermalK, 0.0f, 1.0f);

                    const char* kernelItems[] = {"Pure two-phase",
                                                 "Blocked pure two-phase",
                                                 "Blocked parallel pure two-phase",
                                                 "Checkerboard pure two-phase",
                                                 "Blocked checkerboard pure two-phase",
                                                 "Checkerboard in-place",
                                                 "Checkerboard in-place parallel"};

                    const char* execModeItems[] = {"Iteration complete", "Progressif (chunk)"};

                    ImGui::Combo("Noyau thermique", &thermalKernel, kernelItems, IM_ARRAYSIZE(kernelItems));

                    ImGui::Combo("Mode execution", &thermalExecutionMode, execModeItems, IM_ARRAYSIZE(execModeItems));

                    ImGui::Checkbox("Utiliser voisinage 4", &thermalUseFourNeighbors);

                    const bool blockedKernel = thermalKernel == THERMAL_KERNEL_BLOCKED_PURE_TWO_PHASE ||
                                               thermalKernel == THERMAL_KERNEL_BLOCKED_PARALLEL_PURE_TWO_PHASE ||
                                               thermalKernel == THERMAL_KERNEL_BLOCKED_CHECKERBOARD_PURE_TWO_PHASE ||
                                               thermalKernel == THERMAL_KERNEL_CHECKERBOARD_IN_PLACE_PARALLEL;

                    if (thermalExecutionMode == THERMAL_EXEC_CHUNKED)
                    {
                        if (blockedKernel)
                        {
                            ImGui::SliderInt("Budget chunk (blocs)", &thermalChunkBudgetBlocks, 1, 128);
                        }
                        else
                        {
                            ImGui::SliderInt("Budget chunk (cellules)", &thermalChunkBudgetCells, 1000, 100000);
                        }
                    }

                    ImGui::Spacing();

                    if (thermalRunning)
                    {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.4f, 0.4f, 1.0f));
                        if (ImGui::Button("PAUSE ##Thermal", ImVec2(-1, 35)))
                        {
                            thermalRunning = false;
                        }
                        ImGui::PopStyleColor();
                    }
                    else
                    {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.7f, 0.2f, 1.0f));
                        if (ImGui::Button("LANCER ##Thermal", ImVec2(-1, 35)))
                        {
                            thermalRunning = true;
                        }
                        ImGui::PopStyleColor();
                    }

                    ImGui::Spacing();
                    ImGui::Text("Step               : %d", thermalCurrentStep);
                    ImGui::Text("Cellules modifiees : %d", thermalCellsModified);
                }

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Rendu"))
            {
                ImGui::Spacing();
                ImGui::SliderFloat("Azimut soleil", &renderSunAzimuth, -180.0f, 180.0f, "%.0f deg");
                ImGui::SliderFloat("Hauteur soleil", &renderSunElevation, 5.0f, 85.0f, "%.0f deg");
                ImGui::SliderFloat("Brume debut", &renderFogStart, 100.0f, 2500.0f, "%.0f");
                ImGui::SliderFloat("Brume fin", &renderFogEnd, 300.0f, 5000.0f, "%.0f");

                if (renderFogEnd < renderFogStart + 50.0f)
                {
                    renderFogEnd = renderFogStart + 50.0f;
                }

                ImGui::SliderFloat("Teinte terrain", &renderTintStrength, 0.0f, 1.0f, "%.2f");
                ImGui::SliderFloat("Exposition", &renderExposure, 0.5f, 1.8f, "%.2f");
                ImGui::ColorEdit3("Couleur ciel", renderSkyColor);
                ImGui::ColorEdit3("Couleur brume", renderFogColor);
                ImGui::EndTabItem();
            }

            // ONGLET INFOS
            if (ImGui::BeginTabItem("Infos"))
            {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 1.0f, 0.5f, 1.0f), "====== CAMERA CONTROL MENU ======");

                ImGui::Text("Keyboard :");
                ImGui::BulletText("W : Move forward");
                ImGui::BulletText("S : Move backward");
                ImGui::BulletText("A : Move left");
                ImGui::BulletText("D : Move right");
                ImGui::BulletText("Q : Move up");
                ImGui::BulletText("E : Move down");
                ImGui::BulletText("M : Toggle Mouse/Menu");
                ImGui::BulletText("ESC : Quit");

                ImGui::Spacing();
                ImGui::Text("Mouse :");
                ImGui::BulletText("Move mouse : Rotate camera");
                ImGui::BulletText("Scroll wheel : Zoom in/out");

                ImGui::Separator();
                if (terrain != nullptr)
                {
                    ImGui::Text("Taille Terrain: %d x %d", terrain->getTerrainWidth(), terrain->getTerrainHeight());
                }
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
        ImGui::End();
    }

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void Gui::Shutdown()
{
    if (!ImGui::GetCurrentContext()) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}
