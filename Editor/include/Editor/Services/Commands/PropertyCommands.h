#pragma once

#include "Editor/Services/Commands/ICommand.h"

#include "Core/ObjectId.h"
#include "Scene/SceneObject.h"
#include "Scene/Transform.h"

#include <string>

namespace le::scene
{
    class Scene;
}

namespace le::editor
{
    // 오브젝트 값 하나를 바꾸는 Command들. 모두 "이전 값"과 "새 값"을 들고 있다가 Execute는 새 값, Undo는 이전 값을 넣는다.
    // [주의] 오브젝트는 포인터가 아니라 ObjectId로 들고 있다. 그 사이 지워졌다가 같은 ID로 되살아나도 찾을 수 있다.

    class RenameCommand : public ICommand
    {
    public:
        RenameCommand(scene::Scene& scene, core::ObjectId id, const std::string& oldName, const std::string& newName);

        void Execute() override;
        void Undo() override;
        const char* GetName() const override;

    private:
        scene::Scene& m_scene;
        core::ObjectId m_id;
        std::string m_oldName;
        std::string m_newName;
    };

    class SetTransformCommand : public ICommand
    {
    public:
        SetTransformCommand(scene::Scene& scene, core::ObjectId id, const scene::Transform& before,
                            const scene::Transform& after);

        void Execute() override;
        void Undo() override;
        const char* GetName() const override;

    private:
        void Apply(const scene::Transform& transform);

        scene::Scene& m_scene;
        core::ObjectId m_id;
        scene::Transform m_before;
        scene::Transform m_after;
    };

    class SetColorCommand : public ICommand
    {
    public:
        SetColorCommand(scene::Scene& scene, core::ObjectId id, const scene::Color& before, const scene::Color& after);

        void Execute() override;
        void Undo() override;
        const char* GetName() const override;

    private:
        void Apply(const scene::Color& color);

        scene::Scene& m_scene;
        core::ObjectId m_id;
        scene::Color m_before;
        scene::Color m_after;
    };

    // 지침 표에는 없지만 Inspector의 Active 체크도 되돌릴 수 있어야 해서 추가했다
    class SetActiveCommand : public ICommand
    {
    public:
        SetActiveCommand(scene::Scene& scene, core::ObjectId id, bool before, bool after);

        void Execute() override;
        void Undo() override;
        const char* GetName() const override;

    private:
        void Apply(bool active);

        scene::Scene& m_scene;
        core::ObjectId m_id;
        bool m_before;
        bool m_after;
    };
}
