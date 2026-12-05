#pragma once

#include "Editor/Services/Commands/ICommand.h"

#include "Core/ObjectId.h"
#include "Scene/SceneObject.h"

#include <string>
#include <vector>

namespace le::scene
{
    class Scene;
}

namespace le::editor
{
    // 오브젝트를 하나 이상 만든다. 생성(Create 메뉴)과 복제(Duplicate)가 같이 쓴다.
    // [설계] 복제는 "원본을 복사한 값으로 새로 만들기"라서 생성과 하는 일이 같다.
    //        그래서 지침 표의 DuplicateObjectCommand를 따로 만들지 않고, 이름만 다르게 이 클래스를 쓴다.
    // Undo: 지운다. Redo: 처음 만든 것과 "같은 ID"로 되살린다 (뒤에 쌓인 Command들이 그 ID를 쓰고 있다)
    class CreateObjectCommand : public ICommand
    {
    public:
        CreateObjectCommand(scene::Scene& scene, const std::vector<scene::SceneObject>& objects, const std::string& name);

        void Execute() override;
        void Undo() override;
        const char* GetName() const override;

        // 만든 오브젝트 ID (Execute 뒤에 유효)
        const std::vector<core::ObjectId>& GetCreatedIds() const;

    private:
        scene::Scene& m_scene;
        std::vector<scene::SceneObject> m_objects;
        std::vector<core::ObjectId> m_createdIds;
        std::vector<int> m_orderIndices;
        std::string m_name;
    };

    // 오브젝트들을 지운다. 지우기 전에 값과 목록 위치를 저장해 두었다가 Undo에서 같은 ID로 되살린다.
    class DeleteObjectCommand : public ICommand
    {
    public:
        DeleteObjectCommand(scene::Scene& scene, const std::vector<core::ObjectId>& ids);

        void Execute() override;
        void Undo() override;
        const char* GetName() const override;

    private:
        struct Snapshot
        {
            core::ObjectId id;
            scene::SceneObject object;
            int orderIndex;
        };

        scene::Scene& m_scene;
        std::vector<core::ObjectId> m_ids;
        std::vector<Snapshot> m_snapshots;
    };
}
