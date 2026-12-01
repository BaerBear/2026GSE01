#include "stdafx.h"
#include "PrototypeWorld.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <queue>
#include <utility>

namespace prototype
{
    namespace
    {

        bool Refuge(std::int64_t x, std::int64_t y)
        {
            return (x == 0 && y == 0) || WorldHash(x, y) % 9 == 0;
        }

        void WritePosition(std::ostream& out, const Position& p)
        {
            out << p.cx << ' ' << p.cy << ' ' << p.x << ' ' << p.y << '\n';
        }

        bool ReadPosition(std::istream& in, Position& p, int storedChunkSize)
        {
            if (!(in >> p.cx >> p.cy >> p.x >> p.y) || p.cx < -WorldLimit || p.cx > WorldLimit ||
                p.cy < -WorldLimit || p.cy > WorldLimit || !std::isfinite(p.x) ||
                !std::isfinite(p.y) || p.x < 0 || p.x >= storedChunkSize || p.y < 0 ||
                p.y >= storedChunkSize)
                return false;
            p.x *= float(ChunkSize) / storedChunkSize;
            p.y *= float(ChunkSize) / storedChunkSize;
            return true;
        }

        void WriteLife(std::ostream& out, const LifeRecord& l)
        {
            out << l.walking << ' ' << l.running << ' ' << l.resting;
            for (float e : l.emotions)
                out << ' ' << e;
            out << '\n';
        }

        bool ReadLife(std::istream& in, LifeRecord& l)
        {
            if (!(in >> l.walking >> l.running >> l.resting >> l.emotions[0] >> l.emotions[1] >>
                  l.emotions[2]))
                return false;
            for (float n :
                 {l.walking, l.running, l.resting, l.emotions[0], l.emotions[1], l.emotions[2]})
                if (!std::isfinite(n) || n < 0 || n > 1e9f)
                    return false;
            return true;
        }

        void Increment(unsigned int& value)
        {
            if (value < (std::numeric_limits<unsigned int>::max)())
                ++value;
        }

        void EnsureConnected(Chunk& chunk)
        {
            // Every chunk has matching two-tile exits. Remove isolated walkable pockets.
            std::array<bool, ChunkSize * ChunkSize> reached{};
            std::queue<int> frontier;
            frontier.push(RoadUpper * ChunkSize + RoadLower);
            reached[RoadUpper * ChunkSize + RoadLower] = true;
            const int dx[] = {-1, 1, 0, 0};
            const int dy[] = {0, 0, -1, 1};
            while (!frontier.empty())
            {
                const int index = frontier.front();
                frontier.pop();
                for (int i = 0; i < 4; ++i)
                {
                    const int x = index % ChunkSize + dx[i];
                    const int y = index / ChunkSize + dy[i];
                    if (x < 0 || y < 0 || x >= ChunkSize || y >= ChunkSize)
                        continue;
                    const int next = y * ChunkSize + x;
                    if (!reached[next] && chunk.tiles[next].prop == Prop::None)
                    {
                        reached[next] = true;
                        frontier.push(next);
                    }
                }
            }
            for (int i = 0; i < ChunkSize * ChunkSize; ++i)
                if (!reached[i] && chunk.tiles[i].prop == Prop::None)
                {
                    chunk.tiles[i].prop = Prop::Rock;
                    chunk.tiles[i].cover = GroundCover::None;
                }
        }
    }

    int LifeRecord::Mood() const
    {
        return int(std::max_element(emotions.begin(), emotions.end()) - emotions.begin());
    }

    int LifeRecord::Pattern() const
    {
        if (resting >= walking && resting >= running)
            return 0;
        return running > walking ? 2 : 1;
    }

    Chunk PrototypeWorld::GenerateChunk(std::int64_t cx, std::int64_t cy) const
    {
        Chunk chunk;
        chunk.refuge = Refuge(cx, cy);
        if (LevelOne::InRegion(Place(cx, cy, 0, 0)))
            chunk.refuge = false;
        const auto offset = static_cast<std::int64_t>(combat.seed % 1000000007ULL);
        const auto zone =
            WorldHash((cx - (cx < 0)) / 2 - offset, (cy - (cy < 0)) / 2 + offset) % 3;
        constexpr SurfaceStyle surfaces[] = {SurfaceStyle::Wilderness, SurfaceStyle::Moss,
                                              SurfaceStyle::Ash};
        constexpr GroundCover covers[] = {GroundCover::Flowers, GroundCover::Fern,
                                           GroundCover::Mushrooms};
        for (int y = 0; y < ChunkSize; ++y)
            for (int x = 0; x < ChunkSize; ++x)
            {
                const auto hash =
                    WorldHash(cx * ChunkSize + x + offset, cy * ChunkSize + y - offset);
                Tile& tile = chunk.tiles[y * ChunkSize + x];
                tile.tone = .86f + float(hash % 21) / 100.f;
                const auto location = Place(cx, cy, x + .5f, y + .5f);
                const int town = SettlementWorld::TownAt(location);
                const bool road = SettlementWorld::IsRoad(location);
                const bool reserved = LevelOne::Reserved(location);
                tile.town = town;
                tile.road = road;
                tile.surface = surfaces[zone];
                if (!road && town < 0)
                {
                    // Only thin the old obstacle positions so existing walks remain open.
                    const auto keep = (hash >> 12) % 5;
                    if (hash % 11 == 0)
                    {
                        if (keep < (zone == 1 ? 3u : 1u))
                            tile.prop = Prop::Tree;
                    }
                    else if (hash % 17 == 0 && keep < (zone == 2 ? 3u : 1u))
                        tile.prop = Prop::Rock;
                }
                if (chunk.refuge && x >= RoadUpper - 3 && x <= RoadUpper + 2 &&
                    y >= RoadUpper - 3 && y <= RoadUpper + 2)
                    tile.prop = Prop::None;
                if (chunk.refuge && x == RoadUpper + 4 && y == RoadUpper - 4)
                    tile.prop = Prop::Ruin;
                if (reserved &&
                    !(cx == 0 && cy == 0 && x == RoadUpper + 4 && y == RoadUpper - 4))
                    tile.prop = Prop::None;
                if (town >= 0)
                {
                    tile.surface = GetTownTheme(town).surface;
                    const auto origin = SettlementWorld::Origin(town);
                    const int tx = int((cx - origin.cx) * ChunkSize + x - origin.x);
                    const int ty = int((cy - origin.cy) * ChunkSize + y - origin.y);
                    const auto center = SettlementWorld::Center(town);
                    const int px = int((cx - center.cx) * ChunkSize + x - center.x + .5f);
                    const int py = int((cy - center.cy) * ChunkSize + y - center.y + .5f);
                    tile.boundary = tx == 0 || ty == 0 || tx == TownSize - 1 || ty == TownSize - 1;
                    tile.prop = Prop::None;
                    // Scenery clusters stay near the square; homes own separate scene actors.
                    if (town == 2 && ((px == -6 && py == -2) || (px == -5 && py == 2) ||
                                      (px == -3 && py == 6) || (px == 2 && py == -7)))
                        tile.prop = Prop::Tree;
                    if ((town == 3 || town == 5) &&
                        ((px == -6 && py == -3) || (px == -4 && py == 2)))
                        tile.prop = Prop::Rock;
                    if (town == 6 && px >= -7 && px <= -4 && py >= -3 && py <= 2 && !road)
                    {
                        tile.surface = SurfaceStyle::Water;
                        tile.prop = Prop::Water;
                    }
                    if (town == 6 && px == -4 && (py == 1 || py == 2))
                    {
                        tile.surface = SurfaceStyle::Boardwalk;
                        tile.prop = Prop::None; // A walkable jetty connected to the crossroad.
                    }
                    if (px == 4 && py == -4)
                        tile.prop = town == 0 ? Prop::Ruin : Prop::TownLandmark;
                }
                if (road &&
                    !(town >= 0 && Distance(location, SettlementWorld::Landmark(town)) < .1f))
                    tile.prop = Prop::None;
                if (town < 0 && !road && !reserved && tile.prop == Prop::None &&
                    (hash >> 24) % 7 == 0)
                {
                    const auto variation = (hash >> 35) % 5 == 0 ? 1 : 0;
                    tile.cover = covers[(zone + variation) % 3];
                }
            }
        EnsureConnected(chunk);

        const auto wayside = WorldHash(cx + offset + 137, cy - offset - 73);
        if (!chunk.refuge && wayside % 3 == 0)
        {
            // A handful of off-road spots along the two open chunk lanes.
            constexpr int nearLow = RoadLower - 2, nearHigh = RoadUpper + 2;
            constexpr int farLow = RoadLower - 4, farHigh = RoadUpper + 4;
            constexpr int candidates[][2] = {{nearLow, farLow},  {nearHigh, farLow},
                                               {nearLow, farHigh}, {nearHigh, farHigh},
                                               {farLow, nearLow},  {farHigh, nearLow},
                                               {farLow, nearHigh}, {farHigh, nearHigh}};
            constexpr int count = int(sizeof(candidates) / sizeof(candidates[0]));
            const int first = int((wayside >> 8) % count);
            for (int i = 0; i < count; ++i)
            {
                const auto& candidate = candidates[(first + i) % count];
                const int x = candidate[0], y = candidate[1];
                const int index = y * ChunkSize + x;
                const auto& tile = chunk.tiles[index];
                if (tile.town >= 0 || tile.road || tile.prop != Prop::None ||
                    LevelOne::Reserved(Place(cx, cy, x + .5f, y + .5f)))
                    continue;
                chunk.waysideTile = index;
                chunk.waysideCamp = (wayside >> 16) % 2 == 0;
                chunk.tiles[index].cover = GroundCover::None;
                break;
            }
        }
        return chunk;
    }

    void PrototypeWorld::Stream()
    {
        for (auto it = chunks.begin(); it != chunks.end();)
        {
            if (std::abs(it->first.first - Player().WorldPosition().cx) > ChunkRadius ||
                std::abs(it->first.second - Player().WorldPosition().cy) > ChunkRadius)
                it = chunks.erase(it);
            else
                ++it;
        }
        for (int dy = -ChunkRadius; dy <= ChunkRadius; ++dy)
            for (int dx = -ChunkRadius; dx <= ChunkRadius; ++dx)
            {
                ChunkKey key(Player().WorldPosition().cx + dx, Player().WorldPosition().cy + dy);
                if (chunks.count(key))
                    continue;
                chunks.emplace(key, GenerateChunk(key.first, key.second));
            }
        society.Initialize(*this);
        SyncScene();
        RefreshCollision();
        combat.RestoreActors(*this);
    }

    bool PrototypeWorld::Blocked(Position p) const
    {
        p.Normalize();
        if (p.cx < -WorldLimit || p.cx > WorldLimit || p.cy < -WorldLimit || p.cy > WorldLimit)
            return true;
        auto it = chunks.find({p.cx, p.cy});
        if (it == chunks.end())
            return true;
        const auto solids = collision.find({p.cx, p.cy});
        if (solids != collision.end())
            return solids->second[int(p.y) * ChunkSize + int(p.x)];
        return it->second.tiles[int(p.y) * ChunkSize + int(p.x)].prop != Prop::None;
    }

    bool PrototypeWorld::CanOccupy(Position p, float radius) const
    {
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
            {
                Position test = p;
                test.x += x * radius;
                test.y += y * radius;
                if (Blocked(test))
                    return false;
            }
        return true;
    }

    float PrototypeWorld::NearestFire() const
    {
        float distance = 1000.f;
        for (const auto& entry : Scene().OfType(std::type_index(typeid(SceneryActor))))
        {
            const auto& actor = static_cast<const SceneryActor&>(*entry.second);
            if (actor.kind == SceneryKind::Fire && Scene().Enabled(actor.Id()))
                distance =
                    (std::min)(distance, Distance(Player().WorldPosition(), actor.WorldPosition()));
        }
        return distance;
    }

    void PrototypeWorld::Update(float dt, float sx, float sy, bool running, bool resting)
    {
        deathEffect = (std::max)(0.f, deathEffect - dt);
        if (!Scene().Enabled(Player().Id()))
            return;
        RefreshCollision();
        clock += dt;
        combat.skills.Tick(dt);
        combat.RefreshSkillDiscoveries(*this);
        society.BeginTick(*this, dt);
        const bool active = !dialogueOpen && deathEffect <= 0;
        combat.Update(*this, dt); // Regional encounters continue independently of player input.
        if (!active)
        {
            Player().CancelDash();
            combat.invulnerable = (std::max)(0.f, combat.invulnerable - dt);
        }
        ActorUpdateContext context;
        context.dt = dt;
        context.world = this;
        context.screenX = sx;
        context.screenY = sy;
        context.running = running;
        context.resting = resting;
        context.playerActive = active;
        Scene().Update(context);
        if (Player().health <= 0)
        {
            Die();
            return;
        }
        combat.SaveChanges(*this);
        autosave += dt;
        if (autosave >= 30.f)
        {
            autosave = 0;
            Save();
        }
    }

    void PrototypeWorld::Die()
    {
        if (deathEffect > 0)
            return;
        CloseDialogue();
        Echo echo;
        echo.birth = Player().WorldPosition();
        echo.inherited = life;
        echoes.push_back(echo);
        const bool wantedCleared = society.ClearWantedOnRebirth(*this);
        Player().SetWorldPosition(Position());
        life = LifeRecord();
        combat.OnDeath();
        Player().health = combat.MaximumHealth();
        feeling = 0;
        deathEffect = 2.5f;
        if (echoes.size() >= 2 && mysteryStage == 0)
            mysteryStage = 1;
        Stream();
        notice = L"1레벨의 새 삶을 시작했습니다. 사망한 곳에는 묘비와 영혼이 남고, 계승자는 "
                 L"마을에서 살아갑니다.";
        if (wantedCleared)
            notice += L" 이전 삶의 수배가 해제되었습니다.";
        Save();
    }

    std::wstring LocalDialogue(const DialogueContext& c, int choice)
    {
        if (choice >= 0)
        {
            static const wchar_t* answers[] = {
                L"그 말은 기억할게요. 어쩌면 누군가에게 필요한 불빛이 될지도 모르니까요.",
                L"이름을 잊어도 슬픔은 남는군요. 여기서는 잠시 내려놓아도 괜찮아요.",
                L"분노도 삶의 흔적이겠지요. 하지만 다음 사람이 같은 길을 걸어야 할까요?"};
            return answers[choice];
        }
        std::wstring memory;
        if (c.conversations > 0)
        {
            static const wchar_t* recalled[] = {L"지난번에는 희망을 말했지요. ",
                                                L"당신이 털어놓은 슬픔을 기억해요. ",
                                                L"지난번의 분노가 아직 남아 있나요? "};
            memory = c.previousChoice >= 0 ? recalled[c.previousChoice] : L"다시 와 주었군요. ";
        }
        if (c.guide)
        {
            if (c.mysteryStage >= 2)
                return memory + L"돌에 새겨진 글도 같은 문양이었군요. 죽음마다 생기는 문양… 아직은 "
                                L"이유를 모르겠어요.";
            if (c.mysteryStage == 1)
                return memory + L"서로 다른 묘표에 같은 문양이 나타났어요. 모닥불 오른쪽의 무너진 "
                                L"탑에도 비슷한 흔적이 있어요. 가까이서 F로 살펴보세요.";
            if (c.echoCount > 0)
                return memory + L"당신이 쓰러진 곳에서 낯선 사람이 일어났어요. 얼굴은 달라도 그 "
                                L"걸음은 익숙했지요. 가서 이야기해 보세요.";
            return memory + L"사람들이 밤마다 같은 노랫소리를 들었다고 해요. "
                            L"마을 사람이나 게시판에서 증언을 찾아보세요.";
        }
        static const wchar_t* moods[] = {
            L"본 적 없는 불빛이 그리워요. 누구의 희망이었을까요?",
            L"잃어버린 사람을 기다리는 기분이에요. 그런데 얼굴이 떠오르지 않아요.",
            L"가슴에 이름 없는 분노가 남았어요. 이 감정은 어디에서 왔을까요?"};
        static const wchar_t* patterns[] = {L" 한곳을 오래 지키고 싶어요.",
                                            L" 멀리 난 길을 따라 걷고 싶어요.",
                                            L" 이유도 모른 채 자꾸 달리게 돼요."};
        return memory + moods[c.mood] + patterns[c.pattern];
    }

    DialogueContext PrototypeWorld::Context() const
    {
        DialogueContext c;
        c.guide = speaker < 0;
        c.echoCount = echoes.size();
        c.mysteryStage = mysteryStage;
        if (c.guide)
        {
            c.conversations = guideConversations;
            c.previousChoice = guideChoice;
        }
        else
        {
            const Echo& e = echoes[std::size_t(speaker)];
            c.conversations = e.conversations;
            c.previousChoice = e.lastChoice;
            c.mood = e.inherited.Mood();
            c.pattern = e.inherited.Pattern();
        }
        return c;
    }

    void PrototypeWorld::Interact()
    {
        if (deathEffect > 0)
            return;
        if (dialogueOpen)
        {
            CloseDialogue();
            return;
        }
        if (combat.Interact(*this))
            return;
        if (AtEmberRuin())
        {
            combat.emberStage = EmberStage::Testimony;
            if (mysteryStage == 1)
                mysteryStage = 2;
            notice =
                L"폐탑 조사 · 탄 횃불, 사냥개 발자국, 흰 문 아래 새겨진 자장가를 발견했습니다.";
            Save();
            return;
        }
        if (society.Interact(*this))
            return;
        if (mysteryStage > 0 &&
            Distance(Player().WorldPosition(), SettlementWorld::RuinSite()) < 1.5f)
        {
            mysteryStage = 2;
            notice = L"단서 기록: 탑의 문양과 묘표의 문양이 일치한다. 라우의 마을에 기록을 남기자.";
            Save();
            return;
        }
        float nearest = 2.2f;
        speaker = -1;
        Scene().VisitVisible(
            [&](const Actor& actor, const Position& position)
            {
                const auto npc = dynamic_cast<const SceneryActor*>(&actor);
                if (!npc || (npc->kind != SceneryKind::Guide && npc->kind != SceneryKind::Echo))
                    return;
                const float distance = Distance(Player().WorldPosition(), position);
                if (distance < nearest)
                {
                    nearest = distance;
                    speaker = npc->kind == SceneryKind::Guide ? -1 : static_cast<int>(npc->record);
                }
            });
        if (nearest < 2.2f)
        {
            dialogueName =
                speaker < 0 ? L"라우 · 모닥불지기" : L"계승자 " + std::to_wstring(speaker + 1);
            dialogueText = LocalDialogue(Context(), -1);
            dialogueOpen = true;
            if (speaker < 0)
                Increment(guideConversations);
            else
                Increment(echoes[std::size_t(speaker)].conversations);
            Save();
            return;
        }
        if (mysteryStage > 0 &&
            Distance(Player().WorldPosition(), SettlementWorld::RuinSite()) < 2.5f)
        {
            mysteryStage = 2;
            notice = L"단서 기록: 탑의 문양과 묘표의 문양이 일치한다. 라우의 마을에 기록을 남기자.";
            Save();
            return;
        }
        notice = L"사람이나 단서에 조금 더 가까이 다가가 F를 누르세요.";
    }

    void PrototypeWorld::Choose(int choice)
    {
        if (choice < 0 || choice > 2)
            return;
        if (dialogueOpen && emberTalk != EmberTalk::None)
        {
            ChooseEmberDialogue(choice);
            return;
        }
        if (dialogueOpen && society.speaker >= 0)
        {
            society.Choose(*this, choice);
            return;
        }
        feeling = choice;
        if (!dialogueOpen)
            return;
        life.emotions[choice] += 20;
        dialogueText = LocalDialogue(Context(), choice);
        if (speaker < 0)
            guideChoice = choice;
        else
            echoes[std::size_t(speaker)].lastChoice = choice;
        Save();
    }

    void PrototypeWorld::InitializeStorage()
    {
        wchar_t buffer[32768] = {};
        DWORD n = GetModuleFileNameW(nullptr, buffer, 32768);
        if (!n || n >= 32768)
        {
            storageError = L"실행 경로를 찾지 못해 저장할 수 없습니다.";
            return;
        }
        std::wstring path(buffer, n);
        std::size_t slash = path.find_last_of(L"\\/");
        if (slash == std::wstring::npos)
        {
            storageError = L"저장 경로를 찾지 못했습니다.";
            return;
        }
        std::wstring directory = path.substr(0, slash + 1) + L"saves";
        if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        {
            storageError = L"저장 폴더를 만들 수 없습니다. 폴더 쓰기 권한을 확인하세요.";
            return;
        }
        savePath = directory + L"\\prototype_v1.txt";
        saveEnabled = true;
    }

    bool PrototypeWorld::Save()
    {
        combat.RefreshSkillDiscoveries(*this);
        if (!saveEnabled)
            return false;
        if (echoes.size() > 1000000 || society.history.size() > 1000000 ||
            society.news.size() > 999000 || society.letters.size() > 1000000)
        {
            storageError = L"프로토타입 저장 기록 한도를 넘었습니다. 기존 파일은 유지되며 기록 "
                           L"분할이 필요합니다.";
            return false;
        }
        std::wstring temporary = savePath + L".tmp";
        std::ofstream out(temporary.c_str(), std::ios::binary | std::ios::trunc);
        society.Initialize(*this);
        for (const auto& citizen : society.citizens)
            if (citizen.house < 0)
            {
                storageError = L"마을의 주택 부지가 부족합니다. 기존 저장은 보존합니다.";
                return false;
            }
        out << std::setprecision(17) << "GSE_KO_PROTO_9\n";
        WritePosition(out, Player().WorldPosition());
        out << Player().health << ' ' << feeling << ' ' << mysteryStage << ' ' << guideConversations
            << ' ' << guideChoice << ' ' << clock << '\n';
        WriteLife(out, life);
        out << echoes.size() << '\n';
        for (const Echo& echo : echoes)
        {
            WritePosition(out, echo.birth);
            WriteLife(out, echo.inherited);
            out << echo.conversations << ' ' << echo.lastChoice << '\n';
        }
        combat.Write(out);
        society.Write(out);
        out.flush();
        bool ok = bool(out);
        out.close();
        ok = ok && !out.fail();
        if (!ok || !MoveFileExW(temporary.c_str(),
                                savePath.c_str(),
                                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            storageError = L"저장 실패: 기존 저장은 유지됩니다. 폴더 쓰기 권한을 확인하세요.";
            return false;
        }
        storageError.clear();
        return true;
    }

    void PrototypeWorld::Load()
    {
        if (!saveEnabled)
            return;
        if (GetFileAttributesW(savePath.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            if (GetLastError() != ERROR_FILE_NOT_FOUND)
            {
                saveEnabled = false;
                storageError = L"기존 저장에 접근할 수 없어 자동 저장을 중단했습니다.";
            }
            return;
        }
        std::ifstream in(savePath.c_str(), std::ios::binary);
        Position p;
        LifeRecord l;
        std::vector<Echo> loaded;
        LevelOne loadedCombat;
        SettlementWorld loadedSociety;
        std::string version;
        float hp = 100;
        int mood = 0, stage = 0, choice = -1;
        unsigned int conversations = 0;
        double time = 0;
        std::size_t count = 0;
        bool ok = bool(in >> version) &&
                  (version == "GSE_KO_PROTO_1" || version == "GSE_KO_PROTO_2" ||
                   version == "GSE_KO_PROTO_3" || version == "GSE_KO_PROTO_4" ||
                   version == "GSE_KO_PROTO_5" || version == "GSE_KO_PROTO_6" ||
                   version == "GSE_KO_PROTO_7" || version == "GSE_KO_PROTO_8" ||
                   version == "GSE_KO_PROTO_9") &&
                  ReadPosition(in,
                               p,
                               (version == "GSE_KO_PROTO_4" || version == "GSE_KO_PROTO_5" ||
                                version == "GSE_KO_PROTO_6" || version == "GSE_KO_PROTO_7" ||
                                version == "GSE_KO_PROTO_8" || version == "GSE_KO_PROTO_9")
                                   ? ChunkSize
                                   : 8) &&
                  bool(in >> hp >> mood >> stage >> conversations >> choice >> time) &&
                  std::isfinite(hp) && hp > 0 && hp <= 448 && mood >= 0 && mood < 3 && stage >= 0 &&
                  stage <= 2 && choice >= -1 && choice < 3 && std::isfinite(time) && time >= 0 &&
                  time <= 1e9 && ReadLife(in, l) && bool(in >> count);
        if (ok)
        {
            auto start = in.tellg();
            in.seekg(0, std::ios::end);
            auto remaining = in.tellg() - start;
            in.seekg(start);
            ok = remaining >= 0 && count <= static_cast<std::size_t>(remaining / 24) &&
                 count <= 1000000;
        }
        for (std::size_t i = 0; ok && i < count; ++i)
        {
            Echo e;
            ok = ReadPosition(in,
                              e.birth,
                              (version == "GSE_KO_PROTO_4" || version == "GSE_KO_PROTO_5" ||
                               version == "GSE_KO_PROTO_6" || version == "GSE_KO_PROTO_7" ||
                               version == "GSE_KO_PROTO_8" || version == "GSE_KO_PROTO_9")
                                  ? ChunkSize
                                  : 8) &&
                 ReadLife(in, e.inherited) && bool(in >> e.conversations >> e.lastChoice) &&
                 e.lastChoice >= -1 && e.lastChoice < 3;
            if (ok)
                loaded.push_back(e);
        }
        if (ok)
        {
            if (version != "GSE_KO_PROTO_1")
            {
                float savedMaximumHealth = 100;
                ok = loadedCombat.Read(in, &savedMaximumHealth) && hp <= savedMaximumHealth;
                if (ok)
                    hp = hp / savedMaximumHealth * loadedCombat.MaximumHealth();
            }
            else
            {
                loadedCombat.seed = 0;
                ok = hp <= 100;
            }
            if (ok && (version == "GSE_KO_PROTO_3" || version == "GSE_KO_PROTO_4" ||
                       version == "GSE_KO_PROTO_5" || version == "GSE_KO_PROTO_6" ||
                       version == "GSE_KO_PROTO_7" || version == "GSE_KO_PROTO_8" ||
                       version == "GSE_KO_PROTO_9"))
                ok = loadedSociety.Read(in, count) &&
                     (loadedSociety.history.empty() || loadedSociety.history.back().time <= time);
            if (ok)
            {
                for (const auto& report : loadedSociety.news)
                    ok = ok && report.time <= time;
                for (const auto& letter : loadedSociety.letters)
                    ok = ok && letter.created <= time && letter.completed <= time;
            }
            in >> std::ws;
            ok = ok && in.eof() && (stage == 0 || count >= 2);
        }
        if (!ok)
        {
            saveEnabled = false;
            storageError =
                L"저장 파일이 손상되었거나 다른 버전입니다. 원본을 보존하고 저장을 중단했습니다.";
            return;
        }
        in.close();
        if (version != "GSE_KO_PROTO_9" &&
            !CopyFileW(savePath.c_str(), (savePath + L".before_ember_story.bak").c_str(), TRUE) &&
            GetLastError() != ERROR_FILE_EXISTS)
        {
            saveEnabled = false;
            storageError = L"이야기 업데이트 전 저장 백업에 실패해 자동 저장을 중단했습니다.";
        }
        if (version != "GSE_KO_PROTO_8" && version != "GSE_KO_PROTO_9" &&
            !CopyFileW(
                savePath.c_str(), (savePath + L".before_town_invasions.bak").c_str(), TRUE) &&
            GetLastError() != ERROR_FILE_EXISTS)
        {
            saveEnabled = false;
            storageError = L"몬스터 개편 전 저장 백업에 실패해 자동 저장을 중단했습니다.";
        }
        if (version != "GSE_KO_PROTO_7" && version != "GSE_KO_PROTO_8" &&
            version != "GSE_KO_PROTO_9" &&
            !CopyFileW(savePath.c_str(), (savePath + L".before_agent_ai.bak").c_str(), TRUE) &&
            GetLastError() != ERROR_FILE_EXISTS)
        {
            saveEnabled = false;
            storageError = L"AI 업데이트 전 저장 백업에 실패해 자동 저장을 중단했습니다.";
        }
        // Keep the last original layout before the first compact-town save; never overwrite it.
        if (version != "GSE_KO_PROTO_6" && version != "GSE_KO_PROTO_7" &&
            version != "GSE_KO_PROTO_8" && version != "GSE_KO_PROTO_9" &&
            !CopyFileW(savePath.c_str(), (savePath + L".before_compact_towns.bak").c_str(), TRUE) &&
            GetLastError() != ERROR_FILE_EXISTS)
        {
            saveEnabled = false;
            storageError = L"기존 저장 백업에 실패해 저장을 중단했습니다. 쓰기 권한을 확인하세요.";
        }
        combat = std::move(loadedCombat);
        society = std::move(loadedSociety);
        Player().SetWorldPosition(p);
        chunkActors.clear();
        echoActors.clear();
        homeActors.clear();
        guideActor = 0;
        chunks.clear();
        collision.clear();
        life = l;
        echoes.swap(loaded);
        Player().health = hp;
        feeling = mood;
        mysteryStage = stage;
        guideConversations = conversations;
        guideChoice = choice;
        clock = time;
        notice = L"삶과 월드 기록을 불러왔습니다. 마을과 주민들의 이야기가 계속됩니다.";
        combat.RefreshSkillDiscoveries(*this);
    }
}
