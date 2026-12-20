#include "Gui.hpp"

namespace
{
const ImVec4 accent(0.40f, 0.87f, 0.81f, 1.0f);

void speedControl(ReliefPlayer& player)
{
    ImGui::SliderFloat("Vitesse", &player.speed, 0.1f, 3.0f, "%.2f x", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Règle la vitesse de lecture sans changer le calcul physique.");
}
}

void Gui::DrawReliefPanel(Terrain* terrain)
{
    auto& p = relief;
    if (!terrain)
    {
        ImGui::TextDisabled("Génération du terrain...");
        return;
    }
    ImGui::Spacing();
    ImGui::TextColored(accent, "ÉROSION CONTINUE");
    ImGui::SameLine(ImGui::GetWindowWidth() - 108);
    if (ImGui::SmallButton("Vue oblique")) p.requestView = true;
    ImGui::Spacing();

    if (!p.active())
    {
        ImGui::TextDisabled("Terrain %d x %d", terrain->getTerrainWidth(), terrain->getTerrainHeight());
        ImGui::TextWrapped("La simulation continue jusqu'à ce que tu cliques sur Arrêter.");
        ImGui::Spacing();
        speedControl(p);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 116);
        ImGui::SliderFloat("Écart jour/nuit", &p.dayRange, 0, 40, "%.1f °C", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Paramètre du calcul des fissures. Avec un écart nul, le terrain initial reste stable.");
        ImGui::Checkbox("Teinter les dépôts", &p.tint);
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.02f, 0.39f, 0.39f, 1));
        if (ImGui::Button("Lancer la simulation", ImVec2(-1, 36)))
        {
            thermalRunning = false;
            p.start(*terrain);
        }
        ImGui::PopStyleColor();
        if (!p.error.empty()) ImGui::TextWrapped("%s", p.error.c_str());
        ImGui::TextDisabled("Paramètres illustratifs  /  grille 257 x 257 max.");
        return;
    }

    const char* status = p.before ? "Relief initial" : p.stopped() ? "Arrêtée" : !p.playing() ? "En pause" :
                         !p.hasSurface() ? "Calcul en cours..." : "En cours";
    ImGui::Text("%s", status);
    ImGui::SameLine(175);
    ImGui::TextDisabled("Grille %d x %d", p.width(), p.height());
    ImGui::Spacing();
    const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (!p.stopped())
    {
        ImGui::BeginDisabled(p.before);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.02f, 0.39f, 0.39f, 1));
        if (ImGui::Button(p.playing() ? "Pause" : "Reprendre", ImVec2(w, 32))) p.pause(p.playing());
        ImGui::PopStyleColor();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.63f, 0.22f, 0.13f, 1));
        if (ImGui::Button("Arrêter", ImVec2(-1, 32))) p.stop();
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Fige le relief affiché. Pour reprendre plus tard, utilise Pause.");
        speedControl(p);
    }
    else
    {
        ImGui::TextWrapped("Le relief reste affiché. Restaure le terrain pour recommencer ou changer de modèle.");
    }

    ImGui::BeginDisabled(!p.hasSurface());
    if (ImGui::Button(p.before ? "Voir le résultat" : "Voir avant", ImVec2(w, 26))) p.before = !p.before;
    ImGui::SameLine();
    ImGui::Checkbox("Teinter les dépôts", &p.tint);
    ImGui::EndDisabled();
    if (!p.error.empty()) ImGui::TextWrapped("%s", p.error.c_str());

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const auto& f = p.current();
    ImGui::TextDisabled("Dernier pas de calcul terminé");
    ImGui::Text("Ruptures       %llu", static_cast<unsigned long long>(f.balance.events));
    ImGui::Text("Débris         %.3f m³", f.balance.debrisM3);
    ImGui::Text("Écart masse    %.2e kg", f.balance.massErrorKg);
    ImGui::TextColored(accent, "Variation      %+.3f à %+.3f m", f.low, f.high);
    if (p.completed() && !f.balance.events && p.playing())
        ImGui::TextWrapped("Aucune nouvelle rupture à ce pas. Le calcul continue.");
    if (p.stopped())
    {
        ImGui::Spacing();
        if (ImGui::Button("Restaurer le terrain", ImVec2(-1, 30))) p.reset();
    }
}
