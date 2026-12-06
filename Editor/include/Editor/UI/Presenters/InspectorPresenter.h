#pragma once

#include "Core/Math.h"
#include "Core/ObjectId.h"
#include "Scene/SceneObject.h"

#include <cstdint>
#include <string>

namespace le::scene
{
    class MeshLibrary;
    class Scene;
}

namespace le::editor
{
    class ObjectActions;
    class Selection;

    // Inspector 패널이 그릴 값 (ViewModel)
    struct InspectorState
    {
        uint32_t selectedCount = 0;
        bool hasObject = false;        // 정확히 1개가 선택되어 있고 찾을 수 있을 때만 true
        core::ObjectId id;
        std::string name;
        bool active = true;
        core::Vec3 position;
        core::Vec3 rotationDegrees;    // UI에서는 오일러 각(도)으로 보여 준다
        core::Vec3 scale;
        bool hasMeshRenderer = false;
        std::string meshName;
        scene::Material material;
        bool hasLight = false;
        scene::Light light;
    };

    // Inspector 패널의 Presenter. 선택된 오브젝트 1개의 값을 보여 주고, 편집을 Scene에 반영한다.
    // [설계] 값은 Inspector 자신이 바꾸는 경우가 대부분이라 이벤트 없이 매 프레임 State를 새로 만든다. (오브젝트 1개라 싸다)
    // [설계] 회전은 쿼터니언으로 저장되어 있어서, 매 프레임 오일러 각으로 바꾸면 값이 튈 수 있다
    //        (예: 사용자가 입력한 (180, 0, 0)이 (0, 180, 180)으로 바뀌어 보임). 그래서 사용자가 입력한 오일러 각을
    //        기억해 두고, 쿼터니언이 다른 곳에서 바뀌었을 때만 다시 계산한다.
    // [설계] 드래그 한 번 = Undo 한 번: 드래그하는 동안(OnXxxChanged)은 값을 바로 바꿔서 화면에 보여 주고,
    //        View가 편집이 끝났다고 알려 주면(OnEditEnd) "편집 전 값 → 지금 값"으로 Command를 하나만 기록한다.
    //        편집 전 값은 편집하지 않는 프레임마다 GetState에서 저장해 둔 것을 쓴다.
    //        (위젯이 활성화된 프레임에 이미 값이 바뀌어 있을 수 있어서, 활성화 순간에 저장하면 늦을 수 있다)
    class InspectorPresenter
    {
    public:
        InspectorPresenter(scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection,
                           ObjectActions& actions);

        InspectorPresenter(const InspectorPresenter&) = delete;
        InspectorPresenter& operator=(const InspectorPresenter&) = delete;

        const InspectorState& GetState();

        // View에서 들어오는 사용자 조작
        void OnNameCommitted(const std::string& name);
        void OnActiveChanged(bool active);

        // 위젯(드래그, 색)을 잡았다 / 놓았다
        void OnEditBegin();
        void OnEditEnd();
        // 아래 네 개는 편집 중 미리 보기: Undo 기록 없이 바로 반영한다
        void OnPositionChanged(const core::Vec3& position);
        void OnRotationChanged(const core::Vec3& degrees);
        void OnScaleChanged(const core::Vec3& scale);
        // 머티리얼 (색, Metallic, Roughness, 노멀맵 전체를 한 번에 받는다)
        void OnMaterialChanged(const scene::Material& material);
        // 빛 (M17). 머티리얼과 같이 전체를 한 번에 받는다
        void OnLightChanged(const scene::Light& light);
        int GetLightTypeCount() const;
        const char* GetLightTypeName(int index) const;
        // 노멀맵 콤보에 보여 줄 목록
        int GetNormalMapCount() const;
        const char* GetNormalMapName(int index) const;
        int GetAlbedoMapCount() const;
        const char* GetAlbedoMapName(int index) const;

    private:
        // 선택된 오브젝트 1개. 없거나 여러 개면 nullptr
        scene::SceneObject* FindEditedObject();
        void UpdateRotationCache(core::ObjectId id, const core::Quat& rotation);

        scene::Scene& m_scene;
        const scene::MeshLibrary& m_meshes;
        Selection& m_selection;
        ObjectActions& m_actions;

        InspectorState m_state;

        // 편집 전 값 (편집 중이 아닐 때 매 프레임 갱신)
        bool m_editing;
        core::ObjectId m_stableId;
        scene::Transform m_stableTransform;
        scene::Material m_stableMaterial;
        scene::Light m_stableLight;

        // 회전 표시용 캐시: 이 오브젝트의 이 쿼터니언은 이 오일러 각으로 보여 준다
        core::ObjectId m_rotationCacheId;
        core::Quat m_rotationCacheQuat;
        core::Vec3 m_rotationCacheDegrees;
    };
}
