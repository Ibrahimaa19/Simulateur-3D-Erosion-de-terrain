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
    style.WindowPadding = ImVec2(15, 14);
    style.FramePadding = ImVec2(7, 5);
    style.ItemSpacing = ImVec2(8, 8);
    style.Colors[ImGuiCol_WindowBg] = ImVec4(.055f, .09f, .12f, .97f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(.08f, .19f, .22f, 1);
    style.Colors[ImGuiCol_Button] = ImVec4(.13f, .26f, .31f, 1);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(.12f, .40f, .44f, 1);
    style.Colors[ImGuiCol_ButtonActive] = ImVec4(.06f, .32f, .35f, 1);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(.12f, .20f, .24f, 1);
    style.Colors[ImGuiCol_TabActive] = ImVec4(.06f, .39f, .39f, 1);
    style.Colors[ImGuiCol_SliderGrab] = ImVec4(.30f, .80f, .72f, 1);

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
    // Accueil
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
    // Étape 1 après l’accueil : génération du terrain.
    // ============================================================
    else if (showConfigScreen)
    {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always,
                                ImVec2(0.5f, 0.5f));
        const float height = selectedMethod == GEN_HEIGHTMAP ? 275.f :
                             selectedMethod == GEN_MIDPOINT_DISPLACEMENT ? 355.f :
                             selectedMethod == GEN_FAULT_FORMATION ? 447.f : 515.f;
        ImGui::SetNextWindowSize(ImVec2(std::min(500.f, io.DisplaySize.x), std::min(height, io.DisplaySize.y)));

        ImGui::Begin("1 / 3    Terrain", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoSavedSettings);

        ImGui::TextColored(ImVec4(.42f, .88f, .80f, 1), "Méthode de génération");

        const char* items[] = {"Image (Heightmap)", "Faille (Fault Formation)", "Déplacement du point milieu",
                               "Perlin Noise"};
        ImGui::SetNextItemWidth(-1);
        ImGui::Combo("##Method", &selectedMethod, items, IM_ARRAYSIZE(items));

        ImGui::Separator();
        ImGui::Spacing();

        ImGui::TextColored(ImVec4(.42f, .88f, .80f, 1), "Paramètres du terrain");
        ImGui::Spacing();

        if (selectedMethod == GEN_HEIGHTMAP)
        {
            ImGui::Text("Chargement depuis un fichier image PNG.");
            const char* imgItems[] = {"canyon_heightmap.png",  "fuji_heightmap.png",  "paris_heightmap.png",
                                      "helbert_heightmap.png", "sopka_heightmap.png", "grandCayon_heightmap.png"};
            ImGui::Combo("Fichier source", &selectedImage, imgItems, 6);
        }
        else if (selectedMethod == GEN_FAULT_FORMATION)
        {
            ImGui::Text("Génération par failles.");
            ImGui::InputInt("Largeur (X)", &faultWidth);
            ImGui::InputInt("Hauteur (Z)", &faultHeight);
            ImGui::InputInt("Itérations", &faultIterations, 10, 100);
            ImGui::DragFloatRange2("Hauteur Min/Max", &faultMinHeight, &faultMaxHeight, 1.0f, 0.0f, 500.0f);

            ImGui::Checkbox("Lissage", &faultUseFilter);
            if (faultUseFilter)
            {
                ImGui::SliderFloat("Intensité du filtre", &faultFilter, 0.0f, 1.0f);
            }
        }
        else if (selectedMethod == GEN_MIDPOINT_DISPLACEMENT)
        {
            ImGui::Text("Génération fractale");
            ImGui::InputInt("Taille (2^n + 1)", &midpointSize);
            HelpMarker("Tailles possibles, par exemple 129, 257, 513 ou 1025.");

            ImGui::SliderFloat("Rugosité", &midpointRoughness, 0.0f, 2.0f);
            ImGui::DragFloatRange2("Hauteur Min/Max", &midpointMinHeight, &midpointMaxHeight, 1.0f, 0.0f, 500.0f);
        }
        else if (selectedMethod == GEN_PERLIN_NOISE)
        {
            ImGui::Text("Génération par bruit de Perlin.");
            ImGui::InputInt("Largeur (X)", &perlinWidth);
            ImGui::InputInt("Hauteur (Z)", &perlinHeight);
            ImGui::DragFloatRange2("Hauteur Min/Max", &perlinMinHeight, &perlinMaxHeight, 1.0f, 0.0f, 500.0f);
            ImGui::Separator();
            ImGui::Text("Réglages du bruit");
            ImGui::SliderFloat("Fréquence", &perlinFrequency, 0.001f, 0.1f, "%.4f");
            ImGui::SliderInt("Octaves", &perlinOctaves, 1, 10);
            ImGui::SliderFloat("Persistance", &perlinPersistence, 0.1f, 1.5f);
            ImGui::SliderFloat("Lacunarité", &perlinLacunarity, 1.0f, 5.0f);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.02f, .39f, .39f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.04f, .49f, .48f, 1));

        const bool valid = selectedMethod == GEN_HEIGHTMAP ||
            (selectedMethod == GEN_FAULT_FORMATION && faultWidth > 1 && faultHeight > 1 && faultIterations > 0) ||
            (selectedMethod == GEN_PERLIN_NOISE && perlinWidth > 1 && perlinHeight > 1) ||
            (selectedMethod == GEN_MIDPOINT_DISPLACEMENT && midpointSize >= 3 &&
             ((midpointSize - 1) & (midpointSize - 2)) == 0);
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("Générer le terrain", ImVec2(-1, 42)))
        {
            model = Model::None;
            startGeneration = true;
            showConfigScreen = false;
        }
        ImGui::EndDisabled();
        if (!valid) ImGui::TextWrapped("Vérifie les dimensions et le nombre d'itérations.");
        ImGui::PopStyleColor(2);
        ImGui::End();
    }
    else if (!terrain || model == Model::None)
    {
        ImGui::SetNextWindowPos(ImVec2(16, 16));
        ImGui::SetNextWindowSize(ImVec2(std::clamp(io.DisplaySize.x - 32.f, 1.f, 374.f),
                                         std::clamp(io.DisplaySize.y - 32.f, 1.f, terrain ? 328.f : 90.f)));
        ImGui::Begin("2 / 3    Modèle d'érosion", nullptr, ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
        if (!terrain)
            ImGui::TextDisabled("Génération du terrain en cours...");
        else
        {
            ImGui::TextColored(ImVec4(.42f,.88f,.80f,1), "Terrain prêt   %d x %d",
                               terrain->getTerrainWidth(), terrain->getTerrainHeight());
            ImGui::TextUnformatted("Quel modèle souhaites-tu simuler ?");
            ImGui::Spacing();
            if (ImGui::Button("Thermomécanique", ImVec2(-1, 40)))
                model = Model::Thermomechanical;
            ImGui::TextWrapped("Les cycles de température fissurent la roche. Les débris se déplacent sur les pentes.");
            ImGui::Spacing();
            if (ImGui::Button("Talus classique", ImVec2(-1, 40)))
                model = Model::Talus;
            ImGui::TextWrapped("La matière descend les pentes qui dépassent l'angle de repos.");
            ImGui::Spacing();
            ImGui::Separator();
            if (ImGui::Button("Changer de terrain", ImVec2(-1, 30))) showConfigScreen = true;
            if (model != Model::None) focusSettings = true;
        }
        ImGui::End();
    }
    else
    {
        ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_Appearing);
        ImGui::SetNextWindowSize(ImVec2(std::clamp(io.DisplaySize.x - 32.f, 1.f, 382.f),
                                         std::clamp(io.DisplaySize.y - 32.f, 1.f, 462.f)), ImGuiCond_Appearing);
        ImGui::Begin("3 / 3    Simulation###SimulationSettings", nullptr,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(.42f,.88f,.80f,1), "%s",
                           model == Model::Talus ? "Talus classique" : "Thermomécanique");
        ImGui::SameLine();
        ImGui::TextDisabled("  %d x %d", terrain->getTerrainWidth(), terrain->getTerrainHeight());
        if (ImGui::BeginTabBar("SettingsTabs"))
        {
            if (ImGui::BeginTabItem("Paramètres", nullptr, focusSettings ? ImGuiTabItemFlags_SetSelected : 0))
            {
                focusSettings = false;
                DrawSimulationPanel(*terrain);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Rendu"))
            {
                ImGui::Spacing();
                ImGui::SliderFloat("Azimut soleil", &renderSunAzimuth, -180.0f, 180.0f, "%.0f deg");
                ImGui::SliderFloat("Hauteur soleil", &renderSunElevation, 5.0f, 85.0f, "%.0f deg");
                ImGui::SliderFloat("Début de brume", &renderFogStart, 100.0f, 2500.0f, "%.0f");
                ImGui::SliderFloat("Fin de brume", &renderFogEnd, 300.0f, 5000.0f, "%.0f");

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
                ImGui::TextUnformatted("Commandes");
                ImGui::BulletText("M   Afficher ou masquer le menu");
                ImGui::BulletText("F   Pause ou reprise après le lancement");
                ImGui::BulletText("W / S   Avancer ou reculer");
                ImGui::BulletText("A / D   Déplacement latéral");
                ImGui::BulletText("Q / E   Monter ou descendre");
                ImGui::BulletText("Souris   Orientation en vue libre");
                ImGui::BulletText("Molette   Zoom");
                ImGui::BulletText("Échap   Quitter");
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
