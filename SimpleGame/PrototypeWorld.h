#pragma once

#include "LevelOne.h"
#include "SettlementWorld.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace prototype
{
    struct LifeRecord
    {
        float walking = 0, running = 0, resting = 0; // Seconds, comparable units.
        std::array<float, 3> emotions = {{0, 0, 0}};
        int Mood() const;
        int Pattern() const;
    };

    struct Echo
    {
        Position birth;
        LifeRecord inherited;
        unsigned int conversations = 0;
        int lastChoice = -1;
    };
    enum class Prop
    {
        None,
        Tree,
        Rock,
        Ruin,
        House,
        Fence,
        TownLandmark,
        Water
    };

    struct Tile
    {
        Prop prop = Prop::None;
        float tone = 1.f;
        SurfaceStyle surface = SurfaceStyle::Wilderness;
        GroundCover cover = GroundCover::None;
        bool boundary = false;
        int town = -1;
        bool road = false;
    };

    struct Chunk
    {
        bool refuge = false;
        int waysideTile = -1;
        bool waysideCamp = false;
        std::array<Tile, ChunkSize * ChunkSize> tiles;
    };

    // Fixed, inspectable Korean dialogue for the first prototype. AI integration is
    // deliberately deferred; this context is the future provider boundary.
    struct DialogueContext
    {
        bool guide = true;
        int mood = 0, pattern = 0, previousChoice = -1;
        unsigned int conversations = 0;
        std::size_t echoCount = 0;
        int mysteryStage = 0;
    };

    std::wstring LocalDialogue(const DialogueContext& context, int choice);

    class PrototypeWorld
    {
    public:
        using ChunkKey = std::pair<std::int64_t, std::int64_t>;
        LevelOne combat;
        SettlementWorld society;

        PlayerActor& Player()
        {
            return combat.Player();
        }

        const PlayerActor& Player() const
        {
            return combat.Player();
        }

        SceneGraph& Scene()
        {
            return combat.Scene();
        }

        const SceneGraph& Scene() const
        {
            return combat.Scene();
        }

        LifeRecord life;
        std::vector<Echo> echoes;
        std::map<ChunkKey, Chunk> chunks;
        float deathEffect = 0.f;
        double clock = 0;
        int feeling = 0, mysteryStage = 0;
        unsigned int guideConversations = 0;
        int guideChoice = -1;
        bool dialogueOpen = false;
        std::wstring dialogueName, dialogueText;
        std::wstring notice;
        std::wstring storageError;

        void InitializeStorage();
        void Load();
        bool Save();
        void Stream();
        Chunk GenerateChunk(std::int64_t cx, std::int64_t cy) const;
        void SyncScene();
        void RefreshCollision();
        void Update(float dt, float screenX, float screenY, bool running, bool resting);
        void Die();
        void Interact();
        void Choose(int choice);
        bool AtEmberRuin() const;
        bool OpenEmberDialogue(int town);
        const wchar_t* EmberDialogueChoices() const;
        const wchar_t* EmberObjective() const;

        void CloseDialogue()
        {
            dialogueOpen = false;
            society.speaker = -1;
            emberTalk = EmberTalk::None;
        }

        bool Blocked(Position pos) const;
        bool CanOccupy(Position pos, float radius = .2f) const;
        float NearestFire() const;
        Position EchoPosition(std::size_t index) const;

        Position GuidePosition() const;

        bool SaveEnabled() const
        {
            return saveEnabled;
        }

    private:
        enum class EmberTalk
        {
            None,
            Rumor,
            Testimony,
            Return,
            Done
        };
        EmberTalk emberTalk = EmberTalk::None;
        void ChooseEmberDialogue(int choice);
        std::map<ChunkKey, ActorId> chunkActors;
        std::map<std::size_t, ActorId> echoActors;
        std::map<std::size_t, ActorId> homeActors;
        ActorId guideActor = 0;
        std::map<ChunkKey, std::array<bool, ChunkSize * ChunkSize>> collision;
        std::wstring savePath;
        bool saveEnabled = false;
        float autosave = 0.f;
        int speaker = -1; // -1 guide, otherwise an index in echoes.
        DialogueContext Context() const;
    };
}
