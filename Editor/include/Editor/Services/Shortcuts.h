#pragma once

#include "Platform/KeyCode.h"

#include <string>
#include <vector>

namespace le::platform
{
    class Input;
}

namespace le::scene
{
    class MeshLibrary;
    class Scene;
}

namespace le::editor
{
    class CommandHistory;
    class EditorCamera;
    class ObjectActions;
    class Selection;

    // 단축키로 할 수 있는 동작
    enum class ShortcutAction
    {
        DeleteSelected,   // Delete
        NewScene,         // Ctrl+N
        FocusSelected,    // F
        RenameSelected,   // F2 (Objects 패널이 처리한다)
        Undo,             // Ctrl+Z
        Redo,             // Ctrl+X (사용자가 정한 키)
        DuplicateSelected,// Ctrl+D

        Count // 배열 크기용
    };

    // 키 조합 → 동작. 단축키는 전부 이 클래스의 표 한 곳에서 관리한다.
    // [설계] Input은 "키가 눌렸다"만 알고, 그게 무슨 뜻인지는 여기서 정한다(해석). 키 배치를 바꿀 때 여기 표만 고친다.
    //        메뉴에 보이는 "Ctrl+N" 같은 글자도 같은 표에서 만들어서 실제 키와 표시가 어긋나지 않는다.
    // [설계] 씬을 바꾸는 동작(삭제, 새 씬)과 카메라 포커스는 여기서 바로 실행한다.
    //        이름 바꾸기는 Objects 패널 화면 안의 동작(입력 칸 열기)이라서 "눌렸음"만 남기고 패널이 가져간다.
    //        (명령을 이벤트로 보내지 않는다는 규칙 때문에 EventBus를 쓰지 않았다)
    class Shortcuts
    {
    public:
        Shortcuts(scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection, ObjectActions& actions,
                  CommandHistory& history, EditorCamera& camera);

        Shortcuts(const Shortcuts&) = delete;
        Shortcuts& operator=(const Shortcuts&) = delete;

        // 프레임마다 한 번. keyboardBlocked면(글자 입력 중) 아무 단축키도 실행하지 않는다
        void Update(const platform::Input& input, bool keyboardBlocked);

        // 마지막 Update에서 이 동작이 눌렸나 (다음 Update 전까지 유지된다)
        bool WasTriggered(ShortcutAction action) const;

        // 메뉴에 보여 줄 글자 (예: "Ctrl+N"). 단축키가 없으면 빈 문자열
        const std::string& GetLabel(ShortcutAction action) const;

    private:
        struct Binding
        {
            ShortcutAction action;
            platform::KeyCode key;
            bool ctrl;
            bool shift;
            std::string label;
        };

        void AddBinding(ShortcutAction action, platform::KeyCode key, bool ctrl, bool shift, const char* keyName);
        void Execute(ShortcutAction action);
        void FocusSelected();

        scene::Scene& m_scene;
        const scene::MeshLibrary& m_meshes;
        Selection& m_selection;
        ObjectActions& m_actions;
        CommandHistory& m_history;
        EditorCamera& m_camera;

        std::vector<Binding> m_bindings;
        bool m_triggered[static_cast<int>(ShortcutAction::Count)];
        std::string m_emptyLabel;
    };
}
