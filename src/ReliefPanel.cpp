#include "Gui.hpp"
#include "Terrain.hpp"

namespace
{
const ImVec4 accent(.42f, .88f, .80f, 1);
const ImVec4 green(.02f, .39f, .39f, 1);
const ImVec4 red(.61f, .20f, .14f, 1);

bool actionButton(const char* label, float width, ImVec4 color)
{
    ImGui::PushStyleColor(ImGuiCol_Button, color);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(color.x+.09f, color.y+.09f, color.z+.09f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(color.x*.85f, color.y*.85f, color.z*.85f, 1));
    bool clicked = ImGui::Button(label, ImVec2(width, 35));
    ImGui::PopStyleColor(3);
    return clicked;
}
}

Gui::Playback Gui::playback() const
{
    if (model == Model::Talus) return talusState;
    if (model == Model::None || !relief.active()) return Playback::Ready;
    if (relief.stopped()) return Playback::Stopped;
    return relief.playing() ? Playback::Running : Playback::Paused;
}

void Gui::togglePause()
{
    const auto state = playback();
    if (state != Playback::Running && state != Playback::Paused) return;
    if (model == Model::Talus)
        talusState = state == Playback::Running ? Playback::Paused : Playback::Running;
    else if (!relief.before)
        relief.pause(state == Playback::Running);
}

void Gui::resetPlayback()
{
    relief.reset();
    relief.requestView = false;
    talusState = Playback::Ready;
    thermalCurrentStep = thermalCellsModified = 0;
    initialHeights.clear();
    restoreTerrain = false;
}

void Gui::DrawTalusSettings()
{
    ImGui::SliderFloat("Angle de repos", &talusAngle, 0.f, 90.f, "%.1f°");
    ImGui::SliderFloat("Transfert", &thermalK, 0.f, 1.f, "%.2f");
    ImGui::Checkbox("Limiter aux quatre voisins directs", &thermalUseFourNeighbors);
    if (!ImGui::CollapsingHeader("Calcul avancé")) return;

    const char* kernels[] = {"Pure two-phase", "Blocked pure two-phase", "Blocked parallel pure two-phase",
                             "Checkerboard pure two-phase", "Blocked checkerboard pure two-phase",
                             "Checkerboard in-place", "Checkerboard in-place parallel"};
    const char* modes[] = {"Itération complète", "Progressif"};
    ImGui::TextDisabled("Noyau thermique");
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##kernel", &thermalKernel, kernels, IM_ARRAYSIZE(kernels));
    ImGui::Combo("Exécution", &thermalExecutionMode, modes, IM_ARRAYSIZE(modes));
    if (thermalExecutionMode != THERMAL_EXEC_CHUNKED) return;
    const bool blocked = thermalKernel == THERMAL_KERNEL_BLOCKED_PURE_TWO_PHASE ||
                         thermalKernel == THERMAL_KERNEL_BLOCKED_PARALLEL_PURE_TWO_PHASE ||
                         thermalKernel == THERMAL_KERNEL_BLOCKED_CHECKERBOARD_PURE_TWO_PHASE ||
                         thermalKernel == THERMAL_KERNEL_CHECKERBOARD_IN_PLACE_PARALLEL;
    if (blocked)
        ImGui::SliderInt("Blocs / image", &thermalChunkBudgetBlocks, 1, 128);
    else
        ImGui::SliderInt("Cellules / image", &thermalChunkBudgetCells, 1000, 100000);
}

void Gui::DrawSimulationPanel(Terrain& terrain)
{
    const bool talus = model == Model::Talus;
    const auto state = playback();
    const bool ready = state == Playback::Ready;
    const bool stopped = state == Playback::Stopped;
    const bool paused = state == Playback::Paused;
    const bool comparing = !talus && relief.before;
    ImGui::Spacing();
    const char* status = ready ? "Prête à démarrer" : stopped ? "Arrêtée" : paused ? "En pause" :
                         comparing ? "Relief initial" : !talus && !relief.hasSurface() ? "Calcul en cours..." : "En cours";
    ImGui::TextColored(accent, "%s", status);
    ImGui::SameLine(ImGui::GetWindowWidth() - 130);
    if (ImGui::SmallButton("Vue oblique")) relief.requestView = true;
    ImGui::Spacing();

    // Les commandes restent accessibles même si les options avancées sont dépliées.
    if (!ready && !stopped)
    {
        const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
        ImGui::BeginDisabled(comparing);
        if (actionButton(paused ? "Reprendre" : "Pause", half, green)) togglePause();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (actionButton("Arrêter", -1, red))
        {
            if (talus) talusState = Playback::Stopped;
            else relief.stop();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Conserver le relief final. Pour continuer plus tard, utilise Pause.");
    }
    if (stopped)
    {
        ImGui::TextWrapped("Résultat conservé à l'écran. Restaure le terrain initial pour un nouvel essai.");
        if (actionButton("Restaurer le terrain", -1, green)) restoreTerrain = true;
    }

    if (talus)
    {
        if (!ready)
        {
            ImGui::Text("Itérations terminées   %d", thermalCurrentStep);
            ImGui::Text("Cellules modifiées     %d", thermalCellsModified);
        }
        ImGui::BeginDisabled(!ready);
        DrawTalusSettings();
        ImGui::EndDisabled();
    }
    else
    {
        if (!stopped)
        {
            ImGui::SliderFloat("Vitesse", &relief.speed, .1f, 3.f, "%.2f x", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Vitesse de lecture du résultat.");
        }
        ImGui::BeginDisabled(!ready);
        ImGui::SliderFloat("Écart jour/nuit", &relief.dayRange, 0, 40, "%.1f °C", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        if (ready && relief.dayRange == 0.f) ImGui::TextWrapped("Sans écart thermique, le terrain initial reste stable.");
        ImGui::Checkbox("Teinter les dépôts", &relief.tint);
        if (!ready)
        {
            ImGui::BeginDisabled(!relief.hasSurface());
            if (ImGui::Button(comparing ? "Voir le résultat" : "Voir avant", ImVec2(-1, 26)))
                relief.before = !relief.before;
            ImGui::EndDisabled();
            ImGui::Separator();
            if (relief.completed() == 0)
                ImGui::TextDisabled("Aucun pas terminé pour le moment.");
            else
            {
                const auto& f = relief.current();
                ImGui::TextDisabled("Dernier pas terminé   /   Grille %d x %d", relief.width(), relief.height());
                ImGui::Text("Ruptures       %llu", static_cast<unsigned long long>(f.balance.events));
                ImGui::Text("Débris         %.3f m³", f.balance.debrisM3);
                ImGui::Text("Écart de masse %.2e kg", f.balance.massErrorKg);
                ImGui::TextColored(accent, "Variation      %+.3f à %+.3f m", f.low, f.high);
                if (!f.balance.events && relief.playing())
                    ImGui::TextWrapped("Aucune nouvelle rupture à ce pas. Le calcul continue.");
            }
        }
        if (!relief.error.empty()) ImGui::TextWrapped("%s", relief.error.c_str());
    }

    if (ready)
    {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextWrapped("Le calcul continue jusqu'au clic sur « Arrêter ».");
        if (actionButton("Lancer la simulation", -1, green))
        {
            if (talus)
            {
                initialHeights = *terrain.getData();
                talusState = Playback::Running;
            }
            else relief.start(terrain);
        }
        if (ImGui::Button("Changer de modèle", ImVec2(-1, 30))) model = Model::None;
        if (!talus) ImGui::TextDisabled("Paramètres illustratifs  /  grille 257 x 257 max.");
    }
}
