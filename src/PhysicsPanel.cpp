#include "Gui.hpp"
#include <algorithm>
#include <cstdio>

namespace
{
const ImVec4 cold(0.25f, 0.82f, 1.0f, 1);
const ImVec4 warm(1.0f, 0.55f, 0.28f, 1);
const ImVec4 gold(1.0f, 0.82f, 0.29f, 1);
void legend(const char* left, const char* right, ImVec4 a = warm, ImVec4 b = cold)
{
    ImGui::TextColored(a, "%s", left);
    ImGui::SameLine(180);
    ImGui::TextColored(b, "%s", right);
}

void displayControls(PhysicsPreview& p)
{
    ImGui::BeginDisabled(p.showMap);
    ImGui::Checkbox("Matiere des debris", &p.showDebris);
    ImGui::EndDisabled();
    ImGui::TextDisabled("Relief a l'echelle 1:1");
}

void playback(PhysicsPreview& p)
{
    const auto& f = p.frame();
    ImGui::Spacing();
    if (f.phase == PhysicsPreview::Waiting)
        ImGui::TextDisabled("Initialisation thermique (14 jours)");
    else
    {
        const char* label = f.phase == PhysicsPreview::Heat      ? "1 / 3    Cycle jour - nuit"
                            : f.phase == PhysicsPreview::Fatigue ? "2 / 3    Fissuration et fragmentation"
                                                                 : "3 / 3    Transport gravitaire";
        ImGui::TextColored(cold, "%s", label);
        char caption[80];
        if (f.phase == PhysicsPreview::Heat)
            std::snprintf(caption, sizeof(caption), "Jour 15    %02d h %02d", (f.index - 1) / 2,
                          ((f.index - 1) % 2) * 30);
        else if (f.phase == PhysicsPreview::Fatigue)
            std::snprintf(caption, sizeof(caption), "%d / %d cycles", f.cycles, p.settings.cycles);
        else
            std::snprintf(caption, sizeof(caption), "Pas %d / %d", f.index, f.total);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.02f, 0.45f, 0.58f, 1));
        ImGui::ProgressBar(float(f.index) / f.total, ImVec2(-1, 20), caption);
        ImGui::PopStyleColor();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(p.stopping());
    if (ImGui::Button(p.paused() ? "Reprendre" : "Pause", ImVec2(110, 32)))
        p.pause(!p.paused());
    ImGui::SameLine();
    if (ImGui::Button("Un pas", ImVec2(88, 32)))
        p.stepOnce();
    ImGui::SameLine();
    if (ImGui::Button("Arreter", ImVec2(-1, 32)))
        p.stop();
    ImGui::SetNextItemWidth(154);
    ImGui::SliderInt("Vitesse", &p.framesPerSecond, 1, 60, "%d etapes/s", ImGuiSliderFlags_AlwaysClamp);
    ImGui::EndDisabled();
    if (p.stopping())
        ImGui::TextDisabled("Arret en cours...");
    ImGui::Separator();
    ImGui::Checkbox("Carte sur le relief", &p.showMap);
    if (f.phase == PhysicsPreview::Heat)
    {
        if (ImGui::RadioButton("Temperature", !p.stressMap))
            p.stressMap = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("Contrainte", p.stressMap))
            p.stressMap = true;
        if (!p.stressMap)
            legend("Froid", "Chaud", cold, warm);
        else
            legend("Compression", "Traction", cold, warm);
        ImGui::Text("Temperature   %.2f a %.2f deg C", f.low, f.high);
        ImGui::Text("Contrainte    %.2f a %.2f MPa", f.stressLow, f.stressHigh);
        ImGui::TextDisabled("Relief fixe pendant la diffusion thermique.");
    }
    else if (f.phase == PhysicsPreview::Fatigue)
    {
        legend("Fissure en croissance", "Rupture", gold, ImVec4(1, 0.3f, 0.36f, 1));
        ImGui::Text("Fissure maximale    %.3f mm", f.high);
        ImGui::Text("Ruptures cumulees   %zu", f.fractured);
        if (!f.fractured)
            ImGui::TextDisabled("Relief fixe avant la premiere rupture.");
        displayControls(p);
    }
    else if (f.phase == PhysicsPreview::Transport)
    {
        if (p.showMap)
            legend("Perte de debris", "Depot");
        ImGui::Text("Perte   %zu    |    Depot   %zu", f.eroded, f.deposited);
        ImGui::Text("Volume    %.6f m3", f.volume);
        ImGui::Text("Variation reelle : %+.3f a %+.3f mm", 1000 * f.low, 1000 * f.high);
        if (!f.fractured)
            ImGui::TextWrapped("Aucune rupture. Pas de debris a deplacer.");
        else if (f.index && !f.eroded && !f.deposited)
            ImGui::TextWrapped("Aucun transfert net sur ces pentes.");
        displayControls(p);
    }
    ImGui::Spacing();
    ImGui::TextDisabled("Espace  Pause / reprise    N  Un pas");
}
} // namespace

void Gui::DrawPhysicsPanel(Terrain* terrain)
{
    if (!terrain)
    {
        ImGui::TextDisabled("Generation du terrain...");
        return;
    }
    auto& p = physics;
    ImGui::TextDisabled("%d x %d   /   %d cm", terrain->getTerrainWidth(), terrain->getTerrainHeight(),
                        p.settings.depthCm);
    ImGui::SameLine(213);
    if (ImGui::SmallButton("Vue oblique"))
        obliqueRequested = true;
    ImGui::Separator();
    if (p.live())
    {
        playback(p);
        return;
    }
    if (p.busy())
    {
        ImGui::TextColored(cold, "Calcul direct en cours...");
        return;
    }
    if (!p.ready())
    {
        ImGui::SetNextItemWidth(154);
        ImGui::SliderInt("Profondeur (cm)", &p.settings.depthCm, 0, 100, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(154);
        ImGui::InputInt("Cycles thermiques", &p.settings.cycles, 10000, 100000);
        p.settings.cycles = std::clamp(p.settings.cycles, 0, 1000000000);
        ImGui::SetNextItemWidth(154);
        ImGui::SliderInt("Pas de transport", &p.settings.steps, 0, 1000, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetNextItemWidth(154);
        ImGui::SliderInt("Vitesse", &p.framesPerSecond, 1, 60, "%d etapes/s", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Spacing();
        ImGui::Checkbox("Limiter le transport a 0,25 m/s", &p.settings.limitSpeed);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Borne illustrative du flux sortant. Modifie le calcul.");
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.03f, 0.43f, 0.53f, 1));
        ImGui::BeginDisabled(p.settings.steps == 0);
        if (ImGui::Button("Voir le mouvement", ImVec2(-1, 34)))
            p.showMotion(*terrain);
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
        if (p.settings.steps == 0)
            ImGui::TextDisabled("Choisis au moins un pas de transport.");
        else
            ImGui::TextDisabled("Transport des debris, relief a l'echelle 1:1.");
        if (ImGui::Button("Lancer en direct", ImVec2(-1, 30)))
            p.start(*terrain, true);
        if (ImGui::Button("Pas a pas", ImVec2(144, 28)))
        {
            p.start(*terrain, true);
            p.stepOnce();
        }
        ImGui::SameLine();
        if (ImGui::Button("Calcul direct", ImVec2(-1, 28)))
            p.start(*terrain);
        if (!p.error().empty())
            ImGui::TextWrapped("%s", p.error().c_str());
        ImGui::TextDisabled("Un episode accelere. Parametres illustratifs.");
        return;
    }
    const auto& r = p.result();
    ImGui::TextColored(cold, "Episode termine");
    if (ImGui::RadioButton("Avant", !p.after()))
        p.select(*terrain, false);
    ImGui::SameLine();
    if (ImGui::RadioButton("Apres", p.after()))
        p.select(*terrain, true);
    ImGui::BeginDisabled(!p.after());
    ImGui::Checkbox("Carte du transport", &p.showMap);
    displayControls(p);
    ImGui::EndDisabled();
    if (p.showMap && p.after())
        legend("Perte de debris", "Depot");
    ImGui::Text("Perte   %zu    |    Depot   %zu", r.eroded, r.deposited);
    ImGui::Text("Ruptures    %zu", r.fractured);
    ImGui::Text("Debris      %.5f -> %.5f m3", r.beforeM3, r.afterM3);
    if (!r.fractured)
        ImGui::TextWrapped("Aucune rupture pour ces parametres.");
    ImGui::Separator();
    if (ImGui::Button("Restaurer", ImVec2(126, 30)))
        p.finish(*terrain, false);
    ImGui::SameLine();
    if (ImGui::Button("Garder le resultat", ImVec2(-1, 30)))
        p.finish(*terrain, true);
    ImGui::TextDisabled("Garder enregistre les hauteurs reelles en memoire.");
}
