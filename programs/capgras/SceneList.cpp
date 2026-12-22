#include "SceneList.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

#include "game/CEventMan.h"
#include "game/EventActors.h"
#include "game/EventLights.h"
#include "game/EventSceneLists.h"
#include "game/EventSceneText.h"
#include "game/TaskSound.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResActionCommand.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/res/ResFile.h"

using tp::fwk::ActionCommand;
using tp::fwk::ActionCommandList;
using tp::fwk::ResActionCommand;
using tp::fwk::ResourceManager;
using tp::res::ResFile;
using tp::res::ResourcePack;

static constexpr const char* kSceneFolder = "snow/event/";
static constexpr std::string_view kTextPack = "/event_scrl";
static constexpr const char* kScriptFolder = "snow/script/";

static std::string MakeLower(std::string Text)
{
    std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return Text;
}

static bool IsPackThere(const std::string& Name)
{
    return ResourceManager::GetInstance().GetLoader().GetArchives().Find(tp::fnd::HashTextPtr(Name.c_str())).m_pFile != nullptr;
}

std::string SceneEntry::GetState(void) const
{
    if (!IsPlayable())
    {
        return "cannot be played: " + m_Obstacle;
    }

    std::string State = "plays";

    for (size_t Index = 0; Index < m_Lacks.size(); ++Index)
    {
        State += (Index == 0 ? " without " : ", ") + m_Lacks[Index];
    }

    return State;
}

// ---- What a scene lacks -----------------------------------------------------------------------------------------------------------------

/** @brief What a line of the text, or a command of the lists, is for, where nothing is made of it yet. */
static const char* GetMeaning(std::string_view Key) noexcept
{
    static constexpr std::pair<std::string_view, const char*> kMeanings[] = {
        { "CAMERA_BLUR", "blur" },
        { "CAMERA_BLUR_CURVE", "blur" },
        { "RADIAL_BLUR", "blur" },
        { "DIRECTION_BLUR", "blur" },
        { "CROSS_FADE", "a cross-fade" },
        { "TIME_CURVE", "slow motion" },
        { "OBJ_MESSAGE", "messages to the map" },
        { "APP_VALUE_CURVE", "values on a curve" },
        { "LIGHT", "a light" },
        { "GRID_LIGHT_INDEX", "a light" },
        { "CHARA_LIGHT_INDEX", nullptr }, // -1 but for one of 5,322, and so it asks for nothing
        { "DRAW_EVENT_END", "its own end" },
        { "CHANGE_SHADOW_ENABLE", "a shadow that is switched" },
    };

    const auto Found = std::ranges::find(kMeanings, Key, &std::pair<std::string_view, const char*>::first);

    return Found != std::end(kMeanings) ? Found->second : "something unknown";
}

static const char* GetMeaning(uint32_t Command) noexcept
{
    // The names in the XML beside the lists; see docs/formats/event_scenes.md.
    static constexpr std::pair<uint32_t, const char*> kMeanings[] = {
        { 221, "blur" },                { 223, "blur" },
        { 224, "blur" },
        { 228, "shaders of their own" }, { 229, nullptr }, // the shaking of the controller, of which nothing is seen
        { 232, "messages to the map" }, { 236, "blur" },
        { 238, "the light of effects" }, { 240, "blood" },
    };

    const auto Found = std::ranges::find(kMeanings, Command, &std::pair<uint32_t, const char*>::first);

    return Found != std::end(kMeanings) ? Found->second : "something unknown";
}

/** @brief The same for commands that are built but for some kinds of them. */
static const char* FindSpecialKind(const ActionCommand& Command) noexcept
{
    if (Command.m_Type == EventCutLight::kType)
    {
        const auto& Light = Command.As<EventCutLight>();
        const bool IsFixed = Light.m_Kind == EventCutLight::Kind::PointFixed || Light.m_Kind == EventCutLight::Kind::SpotFixed;

        return !IsFixed || Light.m_bHasIntensityCurve != 0 || Light.m_bHasPlaceCurve != 0 ? "lights that move or change" : nullptr;
    }

    if (Command.m_Type == EventCutModel::kType)
    {
        const auto& Model = Command.As<EventCutModel>();

        return Model.m_CurveCount > 0 || Model.m_DissolveCount > 0 ? "actors that dissolve" : nullptr;
    }

    if (Command.m_Type == EventCutMapLights::kType)
    {
        return Command.As<EventCutMapLights>().m_Group == EventCutMapLights::kDefaultGroup ? "the map's lights" : nullptr;
    }

    if (Command.m_Type == EventCutMaterial::kType)
    {
        const auto& Material = Command.As<EventCutMaterial>();

        return Material.m_StartFrame > 0.0f || Material.m_bHasCurve != 0 ? "materials that change" : nullptr;
    }

    return nullptr;
}

/** @brief What the lists ask for that is not built, and the models that they bring in and that are not there. */
static void LookAtCommands(const std::string& Folder, const ResActionCommand& File, std::set<std::string>& Lacks)
{
    if (File.GetParam() == nullptr)
    {
        return;
    }

    for (const ActionCommandList& List : std::span(File.GetParam()->m_Lists.Get(), File.GetParam()->m_Count))
    {
        for (uint32_t Index = 0; Index < List.m_Count; ++Index)
        {
            const ActionCommand& Command = *List.m_Commands.Get()[Index].Get();
            const char* const pLack = CEventMan::IsCommandBuilt(Command.m_Type) ? FindSpecialKind(Command) : GetMeaning(Command.m_Type);

            if (pLack != nullptr)
            {
                Lacks.insert(pLack);
            }

            if (Command.m_Type != EventCutModel::kType)
            {
                continue;
            }

            const char* const pModel = Command.As<EventCutModel>().m_Model.Get();

            if (const std::string Model = MakeLower(pModel != nullptr ? pModel : ""); !EventActors::IsModelThere(Folder, Model))
            {
                Lacks.insert("the model " + Model);
            }
        }
    }
}

static void FindMissingFiles(const std::string& Folder, const EventSceneText& Text, std::set<std::string>& Lacks)
{
    const auto LookAt = [&Folder, &Lacks](const EventBlock& Block)
    {
        for (const EventModel& Model : Block.m_Models)
        {
            if (!EventActors::IsModelThere(Folder, Model.m_Name))
            {
                Lacks.insert("the model " + Model.m_Name);
            }
        }

        if (!Block.m_Camera.m_File.empty() && !IsPackThere(MakeLower(Folder + Block.m_Camera.m_File + "_emtl")))
        {
            Lacks.insert("a camera");
        }
    };

    LookAt(Text.m_Scene);
    std::ranges::for_each(Text.m_Cuts, LookAt);
}

SceneEntry SceneList::ReadScene(const std::string& FolderName, const ResourcePack& Pack)
{
    SceneEntry Scene;
    Scene.m_Folder = FolderName;
    Scene.m_Name = FolderName;

    if (!Pack.IsReady())
    {
        Scene.m_Obstacle = "its text cannot be read";
        return Scene;
    }

    const std::string Folder = kSceneFolder + FolderName + "/";
    const auto* const pText = dynamic_cast<const ResFile*>(Pack.Find(tp::fnd::HashTextPtr("event.scrl")));
    const EventSceneText Text = pText != nullptr ? ReadEventSceneText(pText->GetHeader()) : ReadEventSceneLists(Pack);
    std::set<std::string> Lacks; // sorted, and each of them once
    Scene.m_CutCount = Text.m_Cuts.size();
    Scene.m_Seconds = Text.m_Length;

    if (Text.m_Cuts.empty())
    {
        Scene.m_Obstacle = "it has no cuts";
        return Scene;
    }

    for (const std::string& Key : Text.m_UnbuiltLines)
    {
        if (const char* const pLack = GetMeaning(Key))
        {
            Lacks.insert(pLack);
        }
    }

    for (const std::unique_ptr<tp::res::Resource>& File : Pack.GetResources())
    {
        if (const auto* const pLists = dynamic_cast<const ResActionCommand*>(File.get()))
        {
            LookAtCommands(Folder, *pLists, Lacks);
        }
    }

    FindMissingFiles(Folder, Text, Lacks);

    if (TaskSound::GetInstance().IsRunning() && TaskSound::GetInstance().FindVoice(("ma_" + FolderName).c_str()) == 0)
    {
        Lacks.insert("a sound");
    }

    Scene.m_Lacks.assign(Lacks.begin(), Lacks.end());

    return Scene;
}

// ---- Where it is played -----------------------------------------------------------------------------------------------------------------

/**
 * @brief The scenes that a script names: texts that begin with EID_ in the constants of its functions, each with its kind and its length in
 * front. Names of functions begin so as well, but none is that of a scene.
 */
void SceneList::ReadScript(const std::string& Name, const ResourcePack& Pack)
{
    static constexpr std::string_view kBeginning = "eid_";
    static constexpr uint8_t kLuaText = 4;
    static constexpr size_t kLengthSize = sizeof(uint32_t);
    static constexpr uint32_t kLongestName = 64;

    const auto* const pFile =
        Pack.IsReady() ? dynamic_cast<const ResFile*>(Pack.Find(tp::fnd::HashTextPtr((Name + ".pak").c_str()))) : nullptr;

    if (pFile == nullptr)
    {
        return;
    }

    const std::span<const uint8_t> Bytes = pFile->GetHeader();
    const auto IsLetter = [](uint8_t Byte, char Letter) { return tolower(Byte) == Letter; };
    std::set<std::string> Names;

    for (auto Place = Bytes.begin();; ++Place)
    {
        Place = std::search(Place, Bytes.end(), kBeginning.begin(), kBeginning.end(), IsLetter);

        if (Place == Bytes.end())
        {
            break;
        }

        const auto Offset = static_cast<size_t>(Place - Bytes.begin());

        if (Offset <= kLengthSize || Bytes[Offset - kLengthSize - 1] != kLuaText)
        {
            continue;
        }

        uint32_t Length = 0; // with the zero at its end
        memcpy(&Length, &Bytes[Offset - kLengthSize], kLengthSize);

        if (Length > kBeginning.size() && Length <= kLongestName && Offset + Length <= Bytes.size())
        {
            Names.emplace(Place, Place + (Length - 1));
        }
    }

    m_ScenesOfScripts[Name].assign(Names.begin(), Names.end());
}

/** @brief "eid_0050_" of "eid_0050_a0010": the part of the story. */
static std::string_view GetStoryPart(std::string_view Name) noexcept
{
    return Name.substr(0, Name.rfind('_') + 1);
}

/** @brief "B_CLIFF_VILLAGE" of "B_CLIFF_VILLAGE_02". */
static std::string_view GetPlaceName(std::string_view Script) noexcept
{
    return Script.substr(0, Script.rfind('_'));
}

/**
 * @brief 13 scenes are named by two scripts (measured). If they are of the same place, the later one was made out of the other, which still
 * has functions that nothing calls: the light of the only such scene fits the later map alone. Else one is that of the trial version, or
 * of a map that comes back in the story's other half: that one counts which has more scenes of the same part of the story, or more at all.
 */
void SceneList::FindPhases(void)
{
    std::set<std::string> Known;
    std::ranges::transform(m_Scenes, std::inserter(Known, Known.end()), &SceneEntry::m_Folder);

    for (auto& [Script, Names] : m_ScenesOfScripts)
    {
        std::erase_if(Names, [&Known](const std::string& Name) { return !Known.contains(MakeLower(Name)); });
    }

    for (SceneEntry& Scene : m_Scenes)
    {
        std::tuple<ptrdiff_t, size_t> Best;

        for (const auto& [Script, Names] : m_ScenesOfScripts)
        {
            const auto Found = std::ranges::find(Names, Scene.m_Folder, &MakeLower);

            if (Found == Names.end())
            {
                continue;
            }

            const auto IsOfPart = [Part = GetStoryPart(*Found)](const std::string& Name) { return GetStoryPart(Name) == Part; };
            const std::tuple<ptrdiff_t, size_t> Weight = { std::ranges::count_if(Names, IsOfPart), Names.size() };

            const bool IsLaterMap = !Scene.m_Phase.empty() && GetPlaceName(Scene.m_Phase) == GetPlaceName(Script);

            if (IsLaterMap || Weight > Best)
            {
                Best = Weight;
                Scene.m_Phase = Script;
                Scene.m_Name = *Found;
            }
        }
    }

    // The scenes are sorted, so the one before is the last that was seen of the same part of the story.
    for (size_t Index = 0; Index < m_Scenes.size(); ++Index)
    {
        SceneEntry& Scene = m_Scenes[Index];

        if (Scene.m_Phase.empty() && Index > 0 && GetStoryPart(m_Scenes[Index - 1].m_Folder) == GetStoryPart(Scene.m_Folder))
        {
            const std::string Part(GetStoryPart(m_Scenes[Index - 1].m_Name));
            Scene.m_Phase = m_Scenes[Index - 1].m_Phase;
            Scene.m_Name = Part + Scene.m_Folder.substr(Part.size());
            Scene.m_bIsPhaseGuessed = true;
        }

        if (Scene.m_Phase.empty() && Scene.IsPlayable())
        {
            Scene.m_Obstacle = "no script names it, so its map is not known";
        }
    }
}

// ---- Files ------------------------------------------------------------------------------------------------------------------------------

void SceneList::Load(void)
{
    ResourceManager& Resources = ResourceManager::GetInstance();
    const size_t FolderLength = std::string_view(kSceneFolder).size();
    Clear();

    for (const std::string& Name : Resources.GetLoader().GetArchives().FindNames(kSceneFolder))
    {
        if (Name.ends_with(kTextPack))
        {
            const std::string Scene = Name.substr(FolderLength, Name.size() - FolderLength - kTextPack.size());
            m_Files.push_back({ Scene, false, Resources.Load(Name.c_str()) });
        }
    }

    for (const std::string& Name : Resources.GetLoader().GetArchives().FindNames(kScriptFolder))
    {
        m_Files.push_back({ Name.substr(std::string_view(kScriptFolder).size()), true, Resources.Load(Name.c_str()) });
    }

    m_FileCount = m_Files.size();
}

bool SceneList::Update(void)
{
    if (m_Files.empty())
    {
        return true;
    }

    std::erase_if(m_Files,
                  [this](const File& Next)
                  {
                      if (Next.m_Pack->IsLoading())
                      {
                          return false;
                      }

                      if (Next.m_bIsScript)
                      {
                          ReadScript(Next.m_Name, *Next.m_Pack);
                      }
                      else
                      {
                          m_Scenes.push_back(ReadScene(Next.m_Name, *Next.m_Pack));
                      }

                      return true;
                  });

    if (!m_Files.empty())
    {
        return false;
    }

    std::ranges::sort(m_Scenes, {}, &SceneEntry::m_Folder);
    FindPhases();
    m_ScenesOfScripts.clear();

    return true;
}

void SceneList::Clear(void) noexcept
{
    m_Files.clear();
    m_FileCount = 0;
    m_Scenes.clear();
    m_ScenesOfScripts.clear();
}
