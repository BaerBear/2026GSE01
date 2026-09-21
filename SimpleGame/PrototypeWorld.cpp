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

        bool ReadPosition(std::istream& in, Position& p)
        {
            return bool(in >> p.cx >> p.cy >> p.x >> p.y) && p.cx >= -WorldLimit &&
                   p.cx <= WorldLimit && p.cy >= -WorldLimit && p.cy <= WorldLimit &&
                   std::isfinite(p.x) && std::isfinite(p.y) && p.x >= 0 && p.x < ChunkSize &&
                   p.y >= 0 && p.y < ChunkSize;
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
            frontier.push(4 * ChunkSize + 3);
            reached[4 * ChunkSize + 3] = true;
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
                    chunk.tiles[i].prop = Prop::Rock;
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
                Chunk chunk;
                chunk.refuge = Refuge(key.first, key.second);
                if (LevelOne::InRegion(Place(key.first, key.second, 0, 0)))
                    chunk.refuge = key.first == 0 && key.second == 0;
                for (int y = 0; y < ChunkSize; ++y)
                    for (int x = 0; x < ChunkSize; ++x)
                    {
                        const auto offset = static_cast<std::int64_t>(combat.seed % 1000000007ULL);
                        const auto hash = WorldHash(key.first * ChunkSize + x + offset,
                                                    key.second * ChunkSize + y - offset);
                        Tile& tile = chunk.tiles[y * ChunkSize + x];
                        tile.tone = .86f + float(hash % 21) / 100.f;
                        const bool road = x == 3 || x == 4 || y == 3 || y == 4;
                        if (!road)
                            tile.prop = hash % 11 == 0 ? Prop::Tree
                                                       : (hash % 17 == 0 ? Prop::Rock : Prop::None);
                        if (chunk.refuge && x >= 2 && x <= 5 && y >= 2 && y <= 6)
                            tile.prop = Prop::None;
                        if (chunk.refuge && x == 6 && y == 2)
                            tile.prop = Prop::Ruin;
                        if (LevelOne::Reserved(Place(key.first, key.second, x + .5f, y + .5f)) &&
                            !(key.first == 0 && key.second == 0 && x == 6 && y == 2))
                            tile.prop = Prop::None;
                    }
                EnsureConnected(chunk);
                chunks.emplace(key, chunk);
            }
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

    Position PrototypeWorld::EchoWanderPosition(std::size_t index) const
    {
        const Echo& echo = echoes[index];
        Position p = echo.birth;
        int pattern = echo.inherited.Pattern();
        float radius = pattern == 0 ? .2f : (pattern == 1 ? .85f : 1.3f);
        float phase = float(
            std::fmod(clock * (pattern == 2 ? .8 : .3) + double(index % 100) * 2.4, 6.2831853));
        p.x += std::cos(phase) * radius;
        p.y += std::sin(phase) * radius;
        p.Normalize();
        // Sweep from birth to avoid crossing an obstacle on a wandering arc.
        float dx = float(p.cx - echo.birth.cx) * ChunkSize + p.x - echo.birth.x;
        float dy = float(p.cy - echo.birth.cy) * ChunkSize + p.y - echo.birth.y;
        for (int i = 1; i <= 10; ++i)
        {
            Position test = echo.birth;
            test.x += dx * i / 10;
            test.y += dy * i / 10;
            if (Blocked(test))
                return echo.birth;
        }
        return p;
    }

    void PrototypeWorld::Update(float dt, float sx, float sy, bool running, bool resting)
    {
        deathEffect = (std::max)(0.f, deathEffect - dt);
        if (dialogueOpen || deathEffect > 0 || !Scene().Enabled(Player().Id()))
            return;
        Scene().Update(dt);
        RefreshCollision();
        clock += dt;
        if (sx != 0 || sy != 0)
        {
            float dx = sx + sy, dy = sy - sx, len = std::sqrt(dx * dx + dy * dy);
            float speed = running ? 3.8f : 2.1f;
            dx = dx / len * speed * dt;
            dy = dy / len * speed * dt;
            Position before = Player().WorldPosition(), candidate = Player().WorldPosition();
            candidate.x += dx;
            if (CanOccupy(candidate))
            {
                candidate.Normalize();
                Player().SetWorldPosition(candidate);
            }
            candidate = Player().WorldPosition();
            candidate.y += dy;
            if (CanOccupy(candidate))
            {
                candidate.Normalize();
                Player().SetWorldPosition(candidate);
            }
            if (Distance(before, Player().WorldPosition()) > .001f)
            {
                if (running)
                    life.running += dt;
                else
                    life.walking += dt;
            }
        }
        Stream();
        float fire = NearestFire();
        if (resting && fire < 2.5f && sx == 0 && sy == 0)
        {
            life.resting += dt;
            Player().health = (std::min)(combat.MaximumHealth(), Player().health + 12 * dt);
        }
        else if (fire > 5.f && !LevelOne::InRegion(Player().WorldPosition()))
            Player().health = (std::max)(0.f, Player().health - dt * .55f);
        life.emotions[feeling] += dt;
        if (Player().health <= 0)
        {
            Die();
            return;
        }
        combat.Update(*this, dt);
        autosave += dt;
        if (autosave >= 30.f)
        {
            autosave = 0;
            Save();
        }
    }

    void PrototypeWorld::Die()
    {
        if (deathEffect > 0 || dialogueOpen)
            return;
        Echo echo;
        echo.birth = Player().WorldPosition();
        echo.inherited = life;
        echoes.push_back(echo);
        Player().SetWorldPosition(Position());
        life = LifeRecord();
        combat.OnDeath();
        Player().health = combat.MaximumHealth();
        feeling = 0;
        deathEffect = 2.5f;
        if (echoes.size() >= 2 && mysteryStage == 0)
            mysteryStage = 1;
        Stream();
        notice = L"새 계승자가 태어났습니다. 묘표가 남은 곳으로 돌아가 보세요.";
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
                return memory +
                       L"돌에 새겨진 글도 같은 문양이었군요. 죽음마다 생기는 문양… 아직은 이유를 모르겠어요.";
            if (c.mysteryStage == 1)
                return memory +
                       L"서로 다른 묘표에 같은 문양이 나타났어요. 모닥불 오른쪽의 무너진 탑에도 비슷한 흔적이 있어요. 가까이서 F로 살펴보세요.";
            if (c.echoCount > 0)
                return memory +
                       L"당신이 쓰러진 곳에서 낯선 사람이 일어났어요. 얼굴은 달라도 그 걸음은 익숙했지요. 가서 이야기해 보세요.";
            return memory +
                   L"이 불 안에서는 안전해요. 밖에서 가까운 적을 자동으로 쏘고, 드랍을 모아 성장하세요. 열두 마리를 쓰러뜨리면 오른쪽 제단이 깨어날 거예요.";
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
        if (mysteryStage > 0 && Distance(Player().WorldPosition(), Place(0, 0, 6.5f, 2.5f)) < 1.5f)
        {
            mysteryStage = 2;
            notice = L"단서 기록: 탑의 문양과 묘표의 문양이 일치한다. 세라에게 돌아가자.";
            Save();
            return;
        }
        float nearest = 2.2f;
        speaker = -1;
        for (const auto& entry : Scene().OfType(std::type_index(typeid(SceneryActor))))
        {
            const auto& npc = static_cast<const SceneryActor&>(*entry.second);
            if ((npc.kind != SceneryKind::Guide && npc.kind != SceneryKind::Echo) ||
                !Scene().Enabled(npc.Id()))
                continue;
            const float distance = Distance(Player().WorldPosition(), npc.WorldPosition());
            if (distance < nearest)
            {
                nearest = distance;
                speaker = npc.kind == SceneryKind::Guide ? -1 : static_cast<int>(npc.record);
            }
        }
        if (nearest < 2.2f)
        {
            dialogueName =
                speaker < 0 ? L"세라 · 불씨지기" : L"계승자 " + std::to_wstring(speaker + 1);
            dialogueText = LocalDialogue(Context(), -1);
            dialogueOpen = true;
            if (speaker < 0)
                Increment(guideConversations);
            else
                Increment(echoes[std::size_t(speaker)].conversations);
            Save();
            return;
        }
        if (mysteryStage > 0 && Distance(Player().WorldPosition(), Place(0, 0, 6.5f, 2.5f)) < 2.5f)
        {
            mysteryStage = 2;
            notice = L"단서 기록: 탑의 문양과 묘표의 문양이 일치한다. 세라에게 돌아가자.";
            Save();
            return;
        }
        notice = L"사람이나 단서에 조금 더 가까이 다가가 F를 누르세요.";
    }

    void PrototypeWorld::Choose(int choice)
    {
        if (choice < 0 || choice > 2)
            return;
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
        if (!saveEnabled)
            return false;
        std::wstring temporary = savePath + L".tmp";
        std::ofstream out(temporary.c_str(), std::ios::binary | std::ios::trunc);
        out << std::setprecision(17) << "GSE_KO_PROTO_2\n";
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
        std::string version;
        float hp = 100;
        int mood = 0, stage = 0, choice = -1;
        unsigned int conversations = 0;
        double time = 0;
        std::size_t count = 0;
        bool ok = bool(in >> version) &&
                  (version == "GSE_KO_PROTO_1" || version == "GSE_KO_PROTO_2") &&
                  ReadPosition(in, p) &&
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
            ok = ReadPosition(in, e.birth) && ReadLife(in, e.inherited) &&
                 bool(in >> e.conversations >> e.lastChoice) && e.lastChoice >= -1 &&
                 e.lastChoice < 3;
            if (ok)
                loaded.push_back(e);
        }
        if (ok)
        {
            if (version == "GSE_KO_PROTO_2")
                ok = loadedCombat.Read(in) && hp <= loadedCombat.MaximumHealth();
            else
            {
                loadedCombat.seed = 0;
                ok = hp <= 100;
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
        // Keep the original v1 save before the first upgrade, without overwriting any backup.
        if (version == "GSE_KO_PROTO_1" &&
            !CopyFileW(savePath.c_str(), (savePath + L".before_level1.bak").c_str(), TRUE) &&
            GetLastError() != ERROR_FILE_EXISTS)
        {
            saveEnabled = false;
            storageError = L"기존 저장 백업에 실패해 저장을 중단했습니다. 쓰기 권한을 확인하세요.";
        }
        combat = std::move(loadedCombat);
        Player().SetWorldPosition(p);
        chunkActors.clear();
        echoActors.clear();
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
        notice = L"지난 삶과 성장 기록을 불러왔습니다. 캠프 밖에서 파밍을 이어가세요.";
    }
}
