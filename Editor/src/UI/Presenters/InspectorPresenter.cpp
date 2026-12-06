#include "Editor/UI/Presenters/InspectorPresenter.h"

#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"

#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

#include <vector>

namespace le::editor
{
    // 스케일이 0이면 행렬의 역행렬(법선 행렬)을 구할 수 없어서 아주 작은 값으로 막는다
    const float kMinScale = 0.001f;

    static float ClampScale(float value)
    {
        if (value > -kMinScale && value < kMinScale)
        {
            if (value < 0.0f)
            {
                return -kMinScale;
            }
            return kMinScale;
        }
        return value;
    }

    // Roughness가 0이면 하이라이트가 한 점에 몰려서 거의 보이지 않는다
    const float kMinRoughness = 0.05f;

    static float ClampRange(float value, float minValue, float maxValue)
    {
        if (value < minValue)
        {
            return minValue;
        }
        if (value > maxValue)
        {
            return maxValue;
        }
        return value;
    }

    InspectorPresenter::InspectorPresenter(scene::Scene& scene, const scene::MeshLibrary& meshes,
                                           Selection& selection, ObjectActions& actions)
        : m_scene(scene)
        , m_meshes(meshes)
        , m_selection(selection)
        , m_actions(actions)
        , m_editing(false)
        , m_stableId()
        , m_stableTransform()
        , m_stableMaterial()
        , m_rotationCacheId()
        , m_rotationCacheQuat()
        , m_rotationCacheDegrees()
    {
    }

    const InspectorState& InspectorPresenter::GetState()
    {
        // 1. 초기화
        m_state = InspectorState();
        m_state.selectedCount = m_selection.GetCount();

        // 2. 정확히 1개 선택일 때만 값을 채운다
        scene::SceneObject* object = FindEditedObject();
        if (object == nullptr)
        {
            return m_state;
        }

        core::ObjectId id = m_selection.GetSelected()[0];

        // 편집 중이 아니면 지금 값을 "편집 전 값"으로 저장해 둔다
        if (!m_editing)
        {
            m_stableId = id;
            m_stableTransform = object->transform;
            m_stableMaterial = object->meshRenderer.material;
            m_stableLight = object->light;
        }

        m_state.hasObject = true;
        m_state.id = id;
        m_state.name = object->name;
        m_state.active = object->active;
        m_state.position = object->transform.GetPosition();
        m_state.scale = object->transform.GetScale();

        // 3. 회전: 다른 오브젝트를 골랐거나 쿼터니언이 다른 곳에서 바뀌었을 때만 오일러 각을 다시 계산한다
        const core::Quat& rotation = object->transform.GetRotation();
        if (id != m_rotationCacheId || !core::IsSameRotation(rotation, m_rotationCacheQuat))
        {
            UpdateRotationCache(id, rotation);
            m_rotationCacheDegrees = core::ToEulerDegrees(rotation);
        }
        m_state.rotationDegrees = m_rotationCacheDegrees;

        // 4. 메시
        m_state.hasMeshRenderer = object->hasMeshRenderer;
        if (object->hasMeshRenderer)
        {
            const std::string* meshName = m_meshes.GetMeshName(object->meshRenderer.mesh);
            if (meshName != nullptr)
            {
                m_state.meshName = *meshName;
            }
            m_state.material = object->meshRenderer.material;
        }

        // 5. 빛
        m_state.hasLight = object->hasLight;
        if (object->hasLight)
        {
            m_state.light = object->light;
        }
        return m_state;
    }

    void InspectorPresenter::OnNameCommitted(const std::string& name)
    {
        if (FindEditedObject() == nullptr)
        {
            return;
        }
        m_actions.Rename(m_selection.GetSelected()[0], name);
    }

    void InspectorPresenter::OnActiveChanged(bool active)
    {
        if (FindEditedObject() == nullptr)
        {
            return;
        }
        m_actions.SetActive(m_selection.GetSelected()[0], active);
    }

    void InspectorPresenter::OnEditBegin()
    {
        m_editing = true;
    }

    void InspectorPresenter::OnEditEnd()
    {
        if (!m_editing)
        {
            return;
        }
        m_editing = false;

        // 편집하던 오브젝트가 그 사이 지워졌으면 기록할 것이 없다
        const scene::SceneObject* object = m_scene.FindObject(m_stableId);
        if (object == nullptr)
        {
            return;
        }

        // 바뀐 것만 Command로 기록한다 (값이 같으면 ObjectActions가 기록하지 않는다)
        m_actions.CommitTransform(m_stableId, m_stableTransform, object->transform);
        if (object->hasMeshRenderer)
        {
            m_actions.CommitMaterial(m_stableId, m_stableMaterial, object->meshRenderer.material);
        }
        if (object->hasLight)
        {
            m_actions.CommitLight(m_stableId, m_stableLight, object->light);
        }
    }

    void InspectorPresenter::OnPositionChanged(const core::Vec3& position)
    {
        scene::SceneObject* object = FindEditedObject();
        if (object == nullptr)
        {
            return;
        }
        object->transform.SetPosition(position);
    }

    void InspectorPresenter::OnRotationChanged(const core::Vec3& degrees)
    {
        scene::SceneObject* object = FindEditedObject();
        if (object == nullptr)
        {
            return;
        }

        // 사용자가 입력한 오일러 각을 그대로 기억해서 다음 프레임에도 같은 숫자가 보이게 한다
        core::Quat rotation = core::Quat::FromEulerDegrees(degrees);
        object->transform.SetRotation(rotation);
        UpdateRotationCache(m_selection.GetSelected()[0], rotation);
        m_rotationCacheDegrees = degrees;
    }

    void InspectorPresenter::OnScaleChanged(const core::Vec3& scale)
    {
        scene::SceneObject* object = FindEditedObject();
        if (object == nullptr)
        {
            return;
        }

        core::Vec3 safeScale(ClampScale(scale.x), ClampScale(scale.y), ClampScale(scale.z));
        object->transform.SetScale(safeScale);
    }

    void InspectorPresenter::OnMaterialChanged(const scene::Material& material)
    {
        scene::SceneObject* object = FindEditedObject();
        if (object == nullptr || !object->hasMeshRenderer)
        {
            return;
        }

        // Metallic / Roughness는 0 ~ 1. Roughness가 0이면 하이라이트가 한 점에 몰려서 거의 안 보여서 조금 남긴다
        scene::Material safeMaterial = material;
        safeMaterial.metallic = ClampRange(safeMaterial.metallic, 0.0f, 1.0f);
        safeMaterial.roughness = ClampRange(safeMaterial.roughness, kMinRoughness, 1.0f);
        object->meshRenderer.material = safeMaterial;
    }

    void InspectorPresenter::OnLightChanged(const scene::Light& light)
    {
        scene::SceneObject* object = FindEditedObject();
        if (object == nullptr || !object->hasLight)
        {
            return;
        }

        // 1. 세기 0 ~ 100, 범위 0.5 ~ 50
        scene::Light safeLight = light;
        safeLight.intensity = ClampRange(safeLight.intensity, 0.0f, 100.0f);
        safeLight.range = ClampRange(safeLight.range, 0.5f, 50.0f);

        // 2. 스포트 각도: 바깥 1 ~ 80도, 안쪽은 0 ~ 바깥 (안쪽이 더 크면 경계가 뒤집힌다)
        safeLight.spotOuterDegrees = ClampRange(safeLight.spotOuterDegrees, 1.0f, 80.0f);
        safeLight.spotInnerDegrees = ClampRange(safeLight.spotInnerDegrees, 0.0f, safeLight.spotOuterDegrees);
        object->light = safeLight;
    }

    int InspectorPresenter::GetLightTypeCount() const
    {
        return static_cast<int>(scene::LightType::Count);
    }

    const char* InspectorPresenter::GetLightTypeName(int index) const
    {
        if (index < 0 || index >= GetLightTypeCount())
        {
            return "";
        }
        return scene::GetLightTypeName(static_cast<scene::LightType>(index));
    }

    int InspectorPresenter::GetNormalMapCount() const
    {
        return static_cast<int>(scene::NormalMap::Count);
    }

    const char* InspectorPresenter::GetNormalMapName(int index) const
    {
        return scene::GetNormalMapName(static_cast<scene::NormalMap>(index));
    }

    int InspectorPresenter::GetAlbedoMapCount() const
    {
        return static_cast<int>(scene::AlbedoMap::Count);
    }

    const char* InspectorPresenter::GetAlbedoMapName(int index) const
    {
        return scene::GetAlbedoMapName(static_cast<scene::AlbedoMap>(index));
    }

    scene::SceneObject* InspectorPresenter::FindEditedObject()
    {
        if (m_selection.GetCount() != 1)
        {
            return nullptr;
        }
        return m_scene.FindObject(m_selection.GetSelected()[0]);
    }

    void InspectorPresenter::UpdateRotationCache(core::ObjectId id, const core::Quat& rotation)
    {
        m_rotationCacheId = id;
        m_rotationCacheQuat = rotation;
    }
}
