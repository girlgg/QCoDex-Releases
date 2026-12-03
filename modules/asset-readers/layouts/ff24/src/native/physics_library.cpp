#include "physics_library.hpp"
#include "serialization/content.hpp"
#include "types.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff24::native::physics_library {
    namespace {
        bool invalid(diagnostics::Failure &failure, std::string message) {
            failure = {"invalid_content", std::move(message)};
            return false;
        }

        /// @brief 三个原生列表根的已证字段及其记录TYPE。
        struct ListLayout {
            std::string_view root, values, names, crc32s, entry_type;
        };
        constexpr ListLayout body_quality{"HavokPhysicsBodyQualityList",
            "bodyQualitys",
            "bodyQualityNames",
            "bodyQualityNameCRC32s",
            "hknpBodyQuality"};
        constexpr ListLayout material{
            "HavokPhysicsMaterialList", "materials", {}, "materialsNameCRC32s", "hknpMaterial"};
        constexpr ListLayout motion_properties{"HavokPhysicsMotionPropertiesList",
            "motionProperties",
            "motionPropertiesNames",
            "motionPropertiesNameCRC32s",
            "hknpMotionProperties"};

        std::uint64_t scalar_bits(ByteSpan bytes) {
            std::uint64_t bits = 0;
            for (std::size_t index = 0; index < bytes.size(); ++index) {
                bits |= std::uint64_t(bytes[index]) << (8 * index);
            }
            return bits;
        }

        bool array_member(const tag0::SourceDocument &source,
            std::uint32_t owner,
            std::string_view name,
            std::uint32_t &target,
            diagnostics::Failure &failure) {
            ByteSpan bytes;
            std::uint32_t type;
            if (!tag0::member(source, owner, 0, name, bytes, type, failure)) {
                return false;
            }
            if (bytes.size() != 16 || tag0::type_format(source, type) != 8) {
                return invalid(failure, std::format("FF24 physics library member {} is not a source hkArray", name));
            }
            return tag0::referenced_item(source, std::uint32_t(bytes.data() - source.data.data()), target, failure);
        }

        /// @brief 同版源TYPE及原生布局共同确认的范围，全部偏移相对所属值。
        struct VerifiedRange {
            std::string_view type, parent;
            std::size_t extent, alignment, members, offset, bytes;
            RangeKind kind;
        };

        // FF24原生描述符c5a4a40/c59c840/c5a6330与源TYPE逐成员核对，
        // 05b9cbc0布局结果及构造/复制指令确认填充，05b7b240确认首槽初始化。
        // surface派生描述符c5a5d40/c5a5ed0由RTTI、类型返回方法和源TYPE交叉绑定。
        constexpr VerifiedRange verified_ranges[] = {
            {"hknpBodyQuality", "hkReferencedObject", 80, 8, 7, 0, 8, RangeKind::initialization},
            {"hknpBodyQuality", "hkReferencedObject", 80, 8, 7, 76, 4, RangeKind::padding},
            {"hknpMaterial", {}, 80, 16, 21, 34, 2, RangeKind::padding},
            {"hknpMaterial", {}, 80, 16, 21, 49, 1, RangeKind::padding},
            {"hknpMaterial", {}, 80, 16, 21, 57, 1, RangeKind::padding},
            {"hknpMaterial", {}, 80, 16, 21, 60, 4, RangeKind::padding},
            {"hknpMaterial", {}, 80, 16, 21, 72, 8, RangeKind::padding},
            {"hknpMotionProperties", {}, 112, 16, 12, 104, 8, RangeKind::padding},
            {"hknpMotionProperties::DeactivationSettings", {}, 24, 4, 10, 21, 3, RangeKind::padding},
            {"hknpCircularSurfaceVelocity", "hknpSurfaceVelocity", 64, 16, 3, 0, 8, RangeKind::initialization},
            {"hknpCircularSurfaceVelocity", "hknpSurfaceVelocity", 64, 16, 3, 25, 7, RangeKind::padding},
            {"hknpLinearSurfaceVelocity", "hknpSurfaceVelocity", 64, 16, 5, 0, 8, RangeKind::initialization},
            {"hknpLinearSurfaceVelocity", "hknpSurfaceVelocity", 64, 16, 5, 26, 2, RangeKind::padding},
            // physicsasset 闭包的源 TYPE 与 05b9cbc0 布局指令复核；原对齐、成员和基类尾部共同限定。
            {"hknpShapeProperty", "hknpShapePropertyBase", 32, 8, 0, 0, 8, RangeKind::initialization},
            {"hknpShapeProperty", "hknpShapePropertyBase", 32, 8, 0, 26, 6, RangeKind::padding},

            // c59e150 / 源 TYPE 1273 的布局指令确认 closedLoop 后的 3 B 对齐区。
            {"hknpLinearParametricCurve", "hknpParametricCurve", 80, 16, 5, 29, 3, RangeKind::padding},

            {"HavokPhysicsAsset", {}, 528, 8, 34, 4, 4, RangeKind::padding},
            {"HavokPhysicsAsset", {}, 528, 8, 34, 524, 4, RangeKind::padding},
            {"HavokPhysicsAsset::ShapeNameProperty", "hknpShapeProperty", 40, 8, 1, 0, 8, RangeKind::initialization},
            {"HavokPhysicsAsset::ShapeNameProperty", "hknpShapeProperty", 40, 8, 1, 26, 6, RangeKind::padding},
            {"HavokPhysicsAsset::CylinderStatsProperty",
                "hknpShapeProperty",
                40,
                8,
                2,
                0,
                8,
                RangeKind::initialization},
            {"HavokPhysicsAsset::CylinderStatsProperty", "hknpShapeProperty", 40, 8, 2, 26, 6, RangeKind::padding},
            {"hkPair", {}, 16, 8, 2, 12, 4, RangeKind::padding},
            {"hkHashMapDetail::Index", {}, 16, 8, 2, 12, 4, RangeKind::padding},
            {"hkRelBitField", {}, 24, 8, 2, 20, 4, RangeKind::padding},
            {"hkBaseObject", {}, 8, 8, 0, 0, 8, RangeKind::initialization},
            {"hkReferencedObject", "hkBaseObject", 24, 8, 2, 0, 8, RangeKind::initialization},
            {"hkRelOffsetBitField", {}, 24, 8, 2, 20, 4, RangeKind::padding},
            {"hknpCompressedMeshShapeTree", "hkcdDefaultStaticMeshTree", 160, 16, 0, 61, 3, RangeKind::padding},
            {"hknpCompressedMeshShapeData", "hkReferencedObject", 272, 16, 4, 0, 8, RangeKind::initialization},
            {"hknpCompressedMeshShapeData", "hkReferencedObject", 272, 16, 4, 24, 8, RangeKind::padding},
            {"hknpCompressedMeshShapeData", "hkReferencedObject", 272, 16, 4, 265, 7, RangeKind::padding},
            {"hknpAngularFrictionConstraintData", "hknpConstraintData", 208, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpAngularFrictionConstraintData", "hknpConstraintData", 208, 16, 1, 34, 14, RangeKind::padding},
            {"hknpShapeConnectivityGraph", "hknpShapeProperty", 40, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpShapeConnectivityGraph", "hknpShapeProperty", 40, 8, 1, 26, 6, RangeKind::padding},
            {"hknpBallAndSocketConstraintData", "hknpConstraintData", 128, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpBallAndSocketConstraintData", "hknpConstraintData", 128, 16, 1, 34, 14, RangeKind::padding},
            {"hknpBreakableCompoundShape", "hknpMaskedShape", 176, 16, 3, 0, 8, RangeKind::initialization},
            {"hknpBreakableCompoundShape", "hknpMaskedShape", 176, 16, 3, 29, 3, RangeKind::padding},
            {"hknpBreakableCompoundShape", "hknpMaskedShape", 176, 16, 3, 36, 4, RangeKind::padding},
            {"hknpBreakableCompoundShape", "hknpMaskedShape", 176, 16, 3, 84, 4, RangeKind::padding},
            {"hknpBreakableCompoundShape", "hknpMaskedShape", 176, 16, 3, 136, 8, RangeKind::padding},
            {"hknpConstraintAtom", {}, 16, 16, 1, 2, 14, RangeKind::padding},
            {"hknpLinearClearanceConstraintData", "hknpConstraintData", 384, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpLinearClearanceConstraintData", "hknpConstraintData", 384, 16, 1, 34, 14, RangeKind::padding},
            {"hknpSetupStabilizationAtom", "hknpConstraintAtom", 16, 16, 3, 2, 2, RangeKind::padding},
            {"hknpRefDragProperties", "hknpShapeProperty", 224, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpRefDragProperties", "hknpShapeProperty", 224, 16, 1, 26, 6, RangeKind::padding},
            {"hknp3dAngConstraintAtom", "hknpConstraintAtom", 16, 16, 2, 2, 2, RangeKind::padding},
            {"hknp3dAngConstraintAtom", "hknpConstraintAtom", 16, 16, 2, 12, 4, RangeKind::padding},
            {"hknpRefMassDistribution", "hkReferencedObject", 80, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpRefMassDistribution", "hkReferencedObject", 80, 16, 1, 24, 8, RangeKind::padding},
            {"hknpDeformableLinConstraintAtom", "hknpConstraintAtom", 96, 16, 5, 2, 14, RangeKind::padding},
            {"hknpCogWheelConstraintData", "hknpConstraintData", 224, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpCogWheelConstraintData", "hknpConstraintData", 224, 16, 1, 34, 14, RangeKind::padding},
            {"hknpDecoratorShape", "hknpShape", 72, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpDecoratorShape", "hknpShape", 72, 8, 1, 29, 3, RangeKind::padding},
            {"hknpDecoratorShape", "hknpShape", 72, 8, 1, 36, 4, RangeKind::padding},
            {"hknpDeformableAngConstraintAtom", "hknpConstraintAtom", 96, 16, 5, 2, 14, RangeKind::padding},
            {"hknpDeformableFixedConstraintData", "hknpConstraintData", 384, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpDeformableFixedConstraintData", "hknpConstraintData", 384, 16, 1, 34, 14, RangeKind::padding},
            {"hknpMassPropertiesTree", "hkReferencedObject", 96, 8, 3, 0, 8, RangeKind::initialization},
            {"hknpStiffSpringConstraintAtom", "hknpConstraintAtom", 48, 16, 6, 2, 14, RangeKind::padding},
            {"hknpStiffSpringConstraintAtom", "hknpConstraintAtom", 48, 16, 6, 40, 8, RangeKind::padding},
            {"hknpSetLocalTransformsConstraintAtom", "hknpConstraintAtom", 144, 16, 2, 2, 14, RangeKind::padding},
            {"hknpSetLocalTranslationsConstraintAtom", "hknpConstraintAtom", 48, 16, 2, 2, 14, RangeKind::padding},
            {"hknpFixedConstraintData", "hknpConstraintData", 240, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpFixedConstraintData", "hknpConstraintData", 240, 16, 1, 34, 14, RangeKind::padding},
            {"hknpMaskedShape", "hknpDecoratorShape", 104, 8, 3, 0, 8, RangeKind::initialization},
            {"hknpMaskedShape", "hknpDecoratorShape", 104, 8, 3, 29, 3, RangeKind::padding},
            {"hknpMaskedShape", "hknpDecoratorShape", 104, 8, 3, 36, 4, RangeKind::padding},
            {"hknpMaskedShape", "hknpDecoratorShape", 104, 8, 3, 84, 4, RangeKind::padding},
            {"hknpSetLocalRotationsConstraintAtom", "hknpConstraintAtom", 112, 16, 2, 2, 14, RangeKind::padding},
            {"hknpLinConstraintAtom", "hknpConstraintAtom", 16, 16, 3, 3, 1, RangeKind::padding},
            {"hknpLinConstraintAtom", "hknpConstraintAtom", 16, 16, 3, 12, 4, RangeKind::padding},
            {"hknpShapeMassPropertiesTree", "hknpShapeProperty", 128, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpShapeMassPropertiesTree", "hknpShapeProperty", 128, 8, 1, 26, 6, RangeKind::padding},
            {"hknpRefMaterial", "hkReferencedObject", 112, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpRefMaterial", "hkReferencedObject", 112, 16, 1, 24, 8, RangeKind::padding},
            {"hknpLinLimitConstraintAtom", "hknpConstraintAtom", 32, 16, 5, 3, 1, RangeKind::padding},
            {"hknpLinLimitConstraintAtom", "hknpConstraintAtom", 32, 16, 5, 20, 12, RangeKind::padding},
            {"hknpHingeConstraintData", "hknpConstraintData", 240, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpHingeConstraintData", "hknpConstraintData", 240, 16, 1, 34, 14, RangeKind::padding},
            {"hknpMaterialDescriptor", {}, 24, 8, 3, 18, 6, RangeKind::padding},
            {"hknp2dAngConstraintAtom", "hknpConstraintAtom", 16, 16, 3, 3, 1, RangeKind::padding},
            {"hknp2dAngConstraintAtom", "hknpConstraintAtom", 16, 16, 3, 12, 4, RangeKind::padding},
            {"hknpAngConstraintAtom", "hknpConstraintAtom", 16, 16, 4, 6, 2, RangeKind::padding},
            {"hknpAngLimitConstraintAtom", "hknpConstraintAtom", 32, 16, 7, 5, 3, RangeKind::padding},
            {"hknpAngLimitConstraintAtom", "hknpConstraintAtom", 32, 16, 7, 24, 8, RangeKind::padding},
            {"hknpLimitedHingeConstraintData", "hknpConstraintData", 320, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpLimitedHingeConstraintData", "hknpConstraintData", 320, 16, 1, 34, 14, RangeKind::padding},
            {"hknpTwistLimitConstraintAtom", "hknpConstraintAtom", 32, 16, 7, 5, 3, RangeKind::padding},
            {"hknpTwistLimitConstraintAtom", "hknpConstraintAtom", 32, 16, 7, 24, 8, RangeKind::padding},
            {"hknpCompositeShape", "hknpShape", 72, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpCompositeShape", "hknpShape", 72, 8, 1, 29, 3, RangeKind::padding},
            {"hknpCompositeShape", "hknpShape", 72, 8, 1, 36, 4, RangeKind::padding},
            {"hknpCompositeShape", "hknpShape", 72, 8, 1, 68, 4, RangeKind::padding},
            {"hknpConeLimitConstraintAtom", "hknpConstraintAtom", 48, 16, 12, 6, 2, RangeKind::padding},
            {"hknpConeLimitConstraintAtom", "hknpConstraintAtom", 48, 16, 12, 40, 8, RangeKind::padding},
            {"hknpEllipticalLimitConstraintAtom", "hknpConstraintAtom", 48, 16, 13, 5, 3, RangeKind::padding},
            {"hknpAngFrictionConstraintAtom", "hknpConstraintAtom", 16, 16, 4, 5, 3, RangeKind::padding},
            {"hknpAngFrictionConstraintAtom", "hknpConstraintAtom", 16, 16, 4, 12, 4, RangeKind::padding},
            {"hknpAngMotorConstraintAtom", "hknpConstraintAtom", 32, 16, 7, 22, 10, RangeKind::padding},
            {"hknpRagdollMotorConstraintAtom", "hknpConstraintAtom", 96, 16, 6, 8, 8, RangeKind::padding},
            {"hknpRagdollMotorConstraintAtom", "hknpConstraintAtom", 96, 16, 6, 88, 8, RangeKind::padding},
            {"hknpExternMeshShape", "hknpCompositeShape", 112, 16, 3, 0, 8, RangeKind::initialization},
            {"hknpExternMeshShape", "hknpCompositeShape", 112, 16, 3, 29, 3, RangeKind::padding},
            {"hknpExternMeshShape", "hknpCompositeShape", 112, 16, 3, 36, 4, RangeKind::padding},
            {"hknpExternMeshShape", "hknpCompositeShape", 112, 16, 3, 68, 12, RangeKind::padding},
            {"hknpExternMeshShape", "hknpCompositeShape", 112, 16, 3, 97, 15, RangeKind::padding},
            {"hknpLinFrictionConstraintAtom", "hknpConstraintAtom", 16, 16, 3, 8, 8, RangeKind::padding},
            {"hknpWheelFrictionConstraintAtom::Axle", {}, 44, 4, 11, 37, 3, RangeKind::padding},
            {"hknpWheelFrictionConstraintAtom", "hknpConstraintAtom", 48, 16, 9, 5, 3, RangeKind::padding},
            {"hknpWheelFrictionConstraintAtom", "hknpConstraintAtom", 48, 16, 9, 12, 4, RangeKind::padding},
            {"hknpLinMotorConstraintAtom", "hknpConstraintAtom", 32, 16, 6, 20, 12, RangeKind::padding},
            {"hknpPointToPathConstraintData", "hknpConstraintData", 224, 16, 5, 0, 8, RangeKind::initialization},
            {"hknpPointToPathConstraintData", "hknpConstraintData", 224, 16, 5, 34, 14, RangeKind::padding},
            {"hknpPointToPathConstraintData", "hknpConstraintData", 224, 16, 5, 93, 3, RangeKind::padding},
            {"hknpShapePropertyBase", "hkReferencedObject", 32, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpShapePropertyBase", "hkReferencedObject", 32, 8, 1, 26, 6, RangeKind::padding},
            {"hknpPulleyConstraintAtom", "hknpConstraintAtom", 64, 16, 6, 2, 14, RangeKind::padding},
            {"hknpRackAndPinionConstraintAtom", "hknpConstraintAtom", 32, 16, 7, 2, 2, RangeKind::padding},
            {"hknpRackAndPinionConstraintAtom", "hknpConstraintAtom", 32, 16, 7, 20, 12, RangeKind::padding},
            {"hknpCogWheelConstraintAtom", "hknpConstraintAtom", 32, 16, 8, 2, 2, RangeKind::padding},
            {"hknpCogWheelConstraintAtom", "hknpConstraintAtom", 32, 16, 8, 24, 8, RangeKind::padding},
            {"hknpBridgeConstraintAtomBase", "hknpConstraintAtom", 32, 16, 2, 2, 6, RangeKind::padding},
            {"hknpBridgeConstraintAtomBase", "hknpConstraintAtom", 32, 16, 2, 24, 8, RangeKind::padding},
            {"hknpPointToPlaneConstraintData", "hknpConstraintData", 208, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpPointToPlaneConstraintData", "hknpConstraintData", 208, 16, 1, 34, 14, RangeKind::padding},
            {"hknpBridgeConstraintAtom", "hknpBridgeConstraintAtomBase", 48, 16, 1, 2, 6, RangeKind::padding},
            {"hknpBridgeConstraintAtom", "hknpBridgeConstraintAtomBase", 48, 16, 1, 24, 8, RangeKind::padding},
            {"hknpBridgeConstraintAtom", "hknpBridgeConstraintAtomBase", 48, 16, 1, 36, 12, RangeKind::padding},
            {"hknpPrismaticConstraintData", "hknpConstraintData", 320, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpPrismaticConstraintData", "hknpConstraintData", 320, 16, 1, 34, 14, RangeKind::padding},
            {"hknpPulleyConstraintData", "hknpConstraintData", 160, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpPulleyConstraintData", "hknpConstraintData", 160, 16, 1, 34, 14, RangeKind::padding},
            {"hknpRackAndPinionConstraintData", "hknpConstraintData", 224, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpRackAndPinionConstraintData", "hknpConstraintData", 224, 16, 1, 34, 14, RangeKind::padding},
            {"hknpCompressedMeshShape", "hknpCompositeShape", 128, 8, 5, 0, 8, RangeKind::initialization},
            {"hknpCompressedMeshShape", "hknpCompositeShape", 128, 8, 5, 29, 3, RangeKind::padding},
            {"hknpCompressedMeshShape", "hknpCompositeShape", 128, 8, 5, 36, 4, RangeKind::padding},
            {"hknpCompressedMeshShape", "hknpCompositeShape", 128, 8, 5, 68, 4, RangeKind::padding},
            {"hknpRagdollConstraintData", "hknpConstraintData", 464, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpRagdollConstraintData", "hknpConstraintData", 464, 16, 1, 34, 14, RangeKind::padding},
            {"hknpShape::MassConfig", "hkReferencedObject", 40, 8, 3, 0, 8, RangeKind::initialization},
            {"hknpShape::MassConfig", "hkReferencedObject", 40, 8, 3, 36, 4, RangeKind::padding},
            {"hknpCompoundShapeCdDynamicTree", "hkcdDynamicTree::DefaultTree32", 40, 8, 0, 18, 6, RangeKind::padding},
            {"hknpCompoundShapeCdDynamicTree", "hkcdDynamicTree::DefaultTree32", 40, 8, 0, 34, 6, RangeKind::padding},
            {"hknpCompoundShapeData", "hkReferencedObject", 96, 8, 4, 0, 8, RangeKind::initialization},
            {"hknpCompoundShapeData", "hkReferencedObject", 96, 8, 4, 90, 6, RangeKind::padding},
            {"hknpShape", "hkReferencedObject", 64, 8, 7, 0, 8, RangeKind::initialization},
            {"hknpShape", "hkReferencedObject", 64, 8, 7, 29, 3, RangeKind::padding},
            {"hknpShape", "hkReferencedObject", 64, 8, 7, 36, 4, RangeKind::padding},
            {"hknpRotationalConstraintData", "hknpConstraintData", 176, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpRotationalConstraintData", "hknpConstraintData", 176, 16, 1, 34, 14, RangeKind::padding},
            {"hknpStiffSpringConstraintData", "hknpConstraintData", 160, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpStiffSpringConstraintData", "hknpConstraintData", 160, 16, 1, 34, 14, RangeKind::padding},
            {"hknpWheelFrictionConstraintData", "hknpConstraintData", 240, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpWheelFrictionConstraintData", "hknpConstraintData", 240, 16, 1, 34, 14, RangeKind::padding},
            {"hknpShapeKeyMask", "hkReferencedObject", 32, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpShapeKeyMask", "hkReferencedObject", 32, 8, 1, 25, 7, RangeKind::padding},
            {"hknpWheelConstraintData", "hknpConstraintData", 432, 16, 3, 0, 8, RangeKind::initialization},
            {"hknpWheelConstraintData", "hknpConstraintData", 432, 16, 3, 34, 14, RangeKind::padding},
            {"hknpWrappedConstraintData", "hknpConstraintData", 48, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpWrappedConstraintData", "hknpConstraintData", 48, 8, 1, 34, 6, RangeKind::padding},
            {"hknpConnectivityGraph", "hkReferencedObject", 104, 8, 4, 0, 8, RangeKind::initialization},
            {"hknpBreakableConstraintData", "hknpWrappedConstraintData", 56, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpBreakableConstraintData", "hknpWrappedConstraintData", 56, 8, 1, 34, 6, RangeKind::padding},
            {"hknpBreakableConstraintData", "hknpWrappedConstraintData", 56, 8, 1, 52, 4, RangeKind::padding},
            {"hknpConstraintData", "hkReferencedObject", 40, 8, 3, 0, 8, RangeKind::initialization},
            {"hknpConstraintData", "hkReferencedObject", 40, 8, 3, 34, 6, RangeKind::padding},
            {"hknpConnectivityGraph::PackedManifold", {}, 32, 8, 6, 25, 1, RangeKind::padding},
            {"hknpConnectivityGraph::PackedManifold", {}, 32, 8, 6, 30, 2, RangeKind::padding},
            {"hknpMalleableConstraintData", "hknpWrappedConstraintData", 112, 16, 3, 0, 8, RangeKind::initialization},
            {"hknpMalleableConstraintData", "hknpWrappedConstraintData", 112, 16, 3, 34, 6, RangeKind::padding},
            {"hknpMalleableConstraintData", "hknpWrappedConstraintData", 112, 16, 3, 97, 3, RangeKind::padding},
            {"hknpMalleableConstraintData", "hknpWrappedConstraintData", 112, 16, 3, 104, 8, RangeKind::padding},
            {"hknpConnectivityGraph::CompressedIntArray", {}, 24, 8, 3, 17, 3, RangeKind::padding},
            {"hknpMeshShape", "hknpCompositeShape", 160, 16, 4, 0, 8, RangeKind::initialization},
            {"hknpMeshShape", "hknpCompositeShape", 160, 16, 4, 29, 3, RangeKind::padding},
            {"hknpMeshShape", "hknpCompositeShape", 160, 16, 4, 36, 4, RangeKind::padding},
            {"hknpMeshShape", "hknpCompositeShape", 160, 16, 4, 68, 12, RangeKind::padding},
            {"hknpMeshShape", "hknpCompositeShape", 160, 16, 4, 152, 8, RangeKind::padding},
            {"hknpMeshShape::GeometrySection", {}, 64, 4, 7, 62, 2, RangeKind::padding},
            {"hknpConstraintMotor", "hkReferencedObject", 32, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpConstraintMotor", "hkReferencedObject", 32, 8, 1, 25, 7, RangeKind::padding},
            {"hknpLimitedForceConstraintMotor", "hknpConstraintMotor", 40, 8, 2, 0, 8, RangeKind::initialization},
            {"hknpLimitedForceConstraintMotor", "hknpConstraintMotor", 40, 8, 2, 25, 7, RangeKind::padding},
            {"hknpMeshShape::ShapeTagTableEntry", {}, 8, 4, 2, 6, 2, RangeKind::padding},
            {"hknpCallbackConstraintMotor",
                "hknpLimitedForceConstraintMotor",
                80,
                8,
                5,
                0,
                8,
                RangeKind::initialization},
            {"hknpCallbackConstraintMotor", "hknpLimitedForceConstraintMotor", 80, 8, 5, 25, 7, RangeKind::padding},
            {"hknpCallbackConstraintMotor", "hknpLimitedForceConstraintMotor", 80, 8, 5, 52, 4, RangeKind::padding},
            {"hknpPositionConstraintMotor",
                "hknpLimitedForceConstraintMotor",
                56,
                8,
                4,
                0,
                8,
                RangeKind::initialization},
            {"hknpPositionConstraintMotor", "hknpLimitedForceConstraintMotor", 56, 8, 4, 25, 7, RangeKind::padding},
            {"hknpSpringDamperConstraintMotor",
                "hknpLimitedForceConstraintMotor",
                48,
                8,
                2,
                0,
                8,
                RangeKind::initialization},
            {"hknpSpringDamperConstraintMotor", "hknpLimitedForceConstraintMotor", 48, 8, 2, 25, 7, RangeKind::padding},
            {"hknpVelocityConstraintMotor",
                "hknpLimitedForceConstraintMotor",
                56,
                8,
                4,
                0,
                8,
                RangeKind::initialization},
            {"hknpVelocityConstraintMotor", "hknpLimitedForceConstraintMotor", 56, 8, 4, 25, 7, RangeKind::padding},
            {"hknpVelocityConstraintMotor", "hknpLimitedForceConstraintMotor", 56, 8, 4, 53, 3, RangeKind::padding},
            {"hknpCompoundShape", "hknpCompositeShape", 272, 16, 8, 0, 8, RangeKind::initialization},
            {"hknpCompoundShape", "hknpCompositeShape", 272, 16, 8, 29, 3, RangeKind::padding},
            {"hknpCompoundShape", "hknpCompositeShape", 272, 16, 8, 36, 4, RangeKind::padding},
            {"hknpCompoundShape", "hknpCompositeShape", 272, 16, 8, 68, 4, RangeKind::padding},
            {"hknpCompoundShape", "hknpCompositeShape", 272, 16, 8, 149, 3, RangeKind::padding},
            {"hknpCompoundShape", "hknpCompositeShape", 272, 16, 8, 156, 4, RangeKind::padding},
            {"hknpBoxShape", "hknpConvexShape", 192, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpBoxShape", "hknpConvexShape", 192, 16, 1, 29, 3, RangeKind::padding},
            {"hknpBoxShape", "hknpConvexShape", 192, 16, 1, 36, 4, RangeKind::padding},
            {"hknpBoxShape", "hknpConvexShape", 192, 16, 1, 114, 14, RangeKind::padding},
            {"hknpSphereShape", "hknpConvexShape", 120, 8, 0, 0, 8, RangeKind::initialization},
            {"hknpSphereShape", "hknpConvexShape", 120, 8, 0, 29, 3, RangeKind::padding},
            {"hknpSphereShape", "hknpConvexShape", 120, 8, 0, 36, 4, RangeKind::padding},
            {"hknpSphereShape", "hknpConvexShape", 120, 8, 0, 114, 6, RangeKind::padding},
            {"hknpCylinderShape", "hknpConvexShape", 160, 16, 2, 0, 8, RangeKind::initialization},
            {"hknpCylinderShape", "hknpConvexShape", 160, 16, 2, 29, 3, RangeKind::padding},
            {"hknpCylinderShape", "hknpConvexShape", 160, 16, 2, 36, 4, RangeKind::padding},
            {"hknpCylinderShape", "hknpConvexShape", 160, 16, 2, 114, 14, RangeKind::padding},
            {"hknpConvexShape", "hknpShape", 120, 8, 2, 0, 8, RangeKind::initialization},
            {"hknpConvexShape", "hknpShape", 120, 8, 2, 29, 3, RangeKind::padding},
            {"hknpConvexShape", "hknpShape", 120, 8, 2, 36, 4, RangeKind::padding},
            {"hknpConvexShape", "hknpShape", 120, 8, 2, 114, 6, RangeKind::padding},
            {"hknpCapsuleShape", "hknpConvexShape", 120, 8, 0, 0, 8, RangeKind::initialization},
            {"hknpCapsuleShape", "hknpConvexShape", 120, 8, 0, 29, 3, RangeKind::padding},
            {"hknpCapsuleShape", "hknpConvexShape", 120, 8, 0, 36, 4, RangeKind::padding},
            {"hknpCapsuleShape", "hknpConvexShape", 120, 8, 0, 114, 6, RangeKind::padding},
            {"hknpMaskedCompoundShape", "hknpMaskedShape", 160, 16, 2, 0, 8, RangeKind::initialization},
            {"hknpMaskedCompoundShape", "hknpMaskedShape", 160, 16, 2, 29, 3, RangeKind::padding},
            {"hknpMaskedCompoundShape", "hknpMaskedShape", 160, 16, 2, 36, 4, RangeKind::padding},
            {"hknpMaskedCompoundShape", "hknpMaskedShape", 160, 16, 2, 84, 4, RangeKind::padding},
            {"hknpMaskedCompoundShape", "hknpMaskedShape", 160, 16, 2, 104, 8, RangeKind::padding},
            {"hknpTriangleShape", "hknpConvexShape", 120, 8, 0, 0, 8, RangeKind::initialization},
            {"hknpTriangleShape", "hknpConvexShape", 120, 8, 0, 29, 3, RangeKind::padding},
            {"hknpTriangleShape", "hknpConvexShape", 120, 8, 0, 36, 4, RangeKind::padding},
            {"hknpTriangleShape", "hknpConvexShape", 120, 8, 0, 114, 6, RangeKind::padding},
            {"hknpDestructionShapeName", "hknpShapeProperty", 40, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpDestructionShapeName", "hknpShapeProperty", 40, 8, 1, 26, 6, RangeKind::padding},
            {"hknpBodyCinfo", {}, 176, 16, 22, 14, 2, RangeKind::padding},
            {"hknpBodyCinfo", {}, 176, 16, 22, 23, 1, RangeKind::padding},
            {"hknpBodyCinfo", {}, 176, 16, 22, 41, 7, RangeKind::padding},
            {"hknpBodyCinfo", {}, 176, 16, 22, 116, 4, RangeKind::padding},
            {"hknpBodyCinfo", {}, 176, 16, 22, 138, 2, RangeKind::padding},
            {"hknpBodyCinfo", {}, 176, 16, 22, 161, 15, RangeKind::padding},
            {"hknpScaledConvexShapeBase", "hknpDecoratorShape", 112, 16, 2, 0, 8, RangeKind::initialization},
            {"hknpScaledConvexShapeBase", "hknpDecoratorShape", 112, 16, 2, 29, 3, RangeKind::padding},
            {"hknpScaledConvexShapeBase", "hknpDecoratorShape", 112, 16, 2, 36, 4, RangeKind::padding},
            {"hknpScaledConvexShapeBase", "hknpDecoratorShape", 112, 16, 2, 72, 8, RangeKind::padding},
            {"hknpScaledConvexShape", "hknpScaledConvexShapeBase", 128, 16, 1, 0, 8, RangeKind::initialization},
            {"hknpScaledConvexShape", "hknpScaledConvexShapeBase", 128, 16, 1, 29, 3, RangeKind::padding},
            {"hknpScaledConvexShape", "hknpScaledConvexShapeBase", 128, 16, 1, 36, 4, RangeKind::padding},
            {"hknpScaledConvexShape", "hknpScaledConvexShapeBase", 128, 16, 1, 72, 8, RangeKind::padding},
            {"hknpDestructionShapeProperties", "hknpShapeProperty", 128, 16, 4, 0, 8, RangeKind::initialization},
            {"hknpDestructionShapeProperties", "hknpShapeProperty", 128, 16, 4, 26, 6, RangeKind::padding},
            {"hknpDestructionShapeProperties", "hknpShapeProperty", 128, 16, 4, 114, 14, RangeKind::padding},
            {"hknpMaterialPalette", "hknpShapeProperty", 48, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpMaterialPalette", "hknpShapeProperty", 48, 8, 1, 26, 6, RangeKind::padding},
            {"hknpDummyShape", "hknpShape", 128, 16, 3, 0, 8, RangeKind::initialization},
            {"hknpDummyShape", "hknpShape", 128, 16, 3, 29, 3, RangeKind::padding},
            {"hknpDummyShape", "hknpShape", 128, 16, 3, 36, 4, RangeKind::padding},
            {"hknpDummyShape", "hknpShape", 128, 16, 3, 97, 7, RangeKind::padding},
            {"hknpDummyShape", "hknpShape", 128, 16, 3, 120, 8, RangeKind::padding},
            {"hknpDestructionShapeUuid", "hknpShapeProperty", 48, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpDestructionShapeUuid", "hknpShapeProperty", 48, 8, 1, 26, 6, RangeKind::padding},
            {"hknpPhysicsSystemData", "hkReferencedObject", 136, 8, 6, 0, 8, RangeKind::initialization},
            {"hknpParticlesColliderShape", "hknpShape", 88, 8, 2, 0, 8, RangeKind::initialization},
            {"hknpParticlesColliderShape", "hknpShape", 88, 8, 2, 29, 3, RangeKind::padding},
            {"hknpParticlesColliderShape", "hknpShape", 88, 8, 2, 36, 4, RangeKind::padding},
            {"hknpPhysicsSystemData::ExtendedBodyCinfo", "hknpBodyCinfo", 192, 16, 2, 14, 2, RangeKind::padding},
            {"hknpPhysicsSystemData::ExtendedBodyCinfo", "hknpBodyCinfo", 192, 16, 2, 23, 1, RangeKind::padding},
            {"hknpPhysicsSystemData::ExtendedBodyCinfo", "hknpBodyCinfo", 192, 16, 2, 41, 7, RangeKind::padding},
            {"hknpPhysicsSystemData::ExtendedBodyCinfo", "hknpBodyCinfo", 192, 16, 2, 116, 4, RangeKind::padding},
            {"hknpPhysicsSystemData::ExtendedBodyCinfo", "hknpBodyCinfo", 192, 16, 2, 138, 2, RangeKind::padding},
            {"hknpPhysicsSystemData::ExtendedBodyCinfo", "hknpBodyCinfo", 192, 16, 2, 161, 15, RangeKind::padding},
            {"hknpPhysicsSystemData::ExtendedBodyCinfo", "hknpBodyCinfo", 192, 16, 2, 184, 8, RangeKind::padding},
            {"hknpConstraintCinfo", {}, 48, 8, 7, 26, 6, RangeKind::padding},
            {"hknpShapeMassProperties", "hknpShapeProperty", 64, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpShapeMassProperties", "hknpShapeProperty", 64, 8, 1, 26, 6, RangeKind::padding},
            {"hknpLodShape", "hknpShape", 208, 16, 7, 0, 8, RangeKind::initialization},
            {"hknpLodShape", "hknpShape", 208, 16, 7, 29, 3, RangeKind::padding},
            {"hknpLodShape", "hknpShape", 208, 16, 7, 36, 4, RangeKind::padding},
            {"hknpLodShape", "hknpShape", 208, 16, 7, 66, 6, RangeKind::padding},
            {"hknpLodShape", "hknpShape", 208, 16, 7, 136, 8, RangeKind::padding},
            {"hknpLodShape", "hknpShape", 208, 16, 7, 200, 8, RangeKind::padding},
            {"hknp6DofConstraintData", "hknpConstraintData", 1024, 16, 8, 0, 8, RangeKind::initialization},
            {"hknp6DofConstraintData", "hknpConstraintData", 1024, 16, 8, 34, 14, RangeKind::padding},
            {"hknp6DofConstraintData", "hknpConstraintData", 1024, 16, 8, 769, 3, RangeKind::padding},
            {"hknpShapeMassConfigProperty", "hknpShapeProperty", 72, 8, 1, 0, 8, RangeKind::initialization},
            {"hknpShapeMassConfigProperty", "hknpShapeProperty", 72, 8, 1, 26, 6, RangeKind::padding},
            {"hknpConstraintGroupDirectSolverSettings", {}, 16, 4, 6, 3, 1, RangeKind::padding},
            {"hknpConstraintGroupCinfo", {}, 40, 8, 5, 5, 3, RangeKind::padding},
            {"hknpConstraintGroupCinfo", {}, 40, 8, 5, 28, 4, RangeKind::padding},
            {"hknp6DofConstraintData::Blueprints", {}, 720, 16, 15, 6, 2, RangeKind::padding},
            {"hknp6DofConstraintData::Blueprints", {}, 720, 16, 15, 24, 8, RangeKind::padding},

            {"hkcdSimdTree", {}, 24, 8, 3, 18, 6, RangeKind::padding},
            {"hkcdSimdTree::Node", "hkcdFourAabb", 128, 16, 3, 114, 14, RangeKind::padding},
            {"hkcdDynamicTree::DynamicStorage16",
                "hkcdDynamicTree::DefaultDynamicStorage",
                24,
                8,
                0,
                18,
                6,
                RangeKind::padding},
            {"hkcdDynamicTree::AnisotropicMetric", {}, 1, 1, 0, 0, 1, RangeKind::empty_storage},
            {"hkcdStaticMeshTree::Base", "hkcdStaticTree::Aabb5BytesTree", 112, 16, 7, 61, 3, RangeKind::padding},
            {"hkcdDefaultStaticMeshTree", "hkcdStaticMeshTree::Base", 160, 16, 3, 61, 3, RangeKind::padding},
            {"hkcdDynamicTree::DefaultTree32", "hkcdDynamicTree::Tree", 40, 8, 0, 18, 6, RangeKind::padding},
            {"hkcdDynamicTree::DefaultTree32", "hkcdDynamicTree::Tree", 40, 8, 0, 34, 6, RangeKind::padding},
            {"hkcdCompressedAabbCodecs::AabbCodecBase", {}, 1, 1, 0, 0, 1, RangeKind::empty_storage},
            {"hkcdStaticTree::AabbTreeBase", {}, 1, 1, 0, 0, 1, RangeKind::empty_storage},
            {"hkcdDynamicTree::Tree", "hkcdDynamicTree::DynamicStorage16", 40, 8, 3, 18, 6, RangeKind::padding},
            {"hkcdDynamicTree::Tree", "hkcdDynamicTree::DynamicStorage16", 40, 8, 3, 34, 6, RangeKind::padding},
            {"hkcdDynamicTree::DefaultDynamicStorage",
                "hkcdDynamicTree::DynamicStorage",
                24,
                8,
                0,
                18,
                6,
                RangeKind::padding},
            {"hkcdDynamicTree::DynamicStorage",
                "hkcdDynamicTree::AnisotropicMetric",
                24,
                8,
                2,
                18,
                6,
                RangeKind::padding},
        };

        RangeKind range_kind(
            const tag0::SourceDocument &source, std::uint32_t owner, std::size_t offset, std::size_t bytes) {
            const auto &type = source.types[owner];
            // 05b7b240 的共享基类构造写入对象首槽；源字节仍保留为未装载的原值。
            if (offset == 0 && bytes == 8) {
                for (auto current = owner; current; current = source.types[current].parent) {
                    if (source.types[current].name == "hkReferencedObject" &&
                        tag0::type_extent(source, current) == 24) {
                        return RangeKind::initialization;
                    }
                }
            }
            const auto parent = type.parent ? std::string_view(source.types[type.parent].name) : std::string_view{};
            auto alignment = type.alignment;
            for (auto current = type.parent; !alignment && current; current = source.types[current].parent) {
                alignment = source.types[current].alignment;
            }
            for (const auto &layout : verified_ranges) {
                if (type.name == layout.type && parent == layout.parent &&
                    tag0::type_extent(source, owner) == layout.extent && alignment == layout.alignment &&
                    type.members.size() == layout.members && offset == layout.offset && bytes == layout.bytes) {
                    return layout.kind;
                }
            }
            return RangeKind::unparsed;
        }

        void keep_range(Library &library, Value &value, std::size_t begin, std::size_t end) {
            if (begin == end) {
                return;
            }
            ValueRange range{begin,
                value.bytes.subspan(begin, end - begin),
                range_kind(library.source, value.type, begin, end - begin)};
            switch (range.kind) {
            case RangeKind::padding:
                library.padding_bytes += range.bytes.size();
                break;
            case RangeKind::initialization:
                library.initialization_bytes += range.bytes.size();
                break;
            case RangeKind::empty_storage:
                library.empty_storage_bytes += range.bytes.size();
                break;
            case RangeKind::unparsed:
                library.unparsed_bytes += range.bytes.size();
                break;
            }
            value.ranges.push_back(range);
        }

        /** @brief 按源TYPE读取值、继承成员和定长数组，源ITEM引用保持独立身份。 */
        bool read_value(Library &library,
            std::uint32_t owner,
            ByteSpan instance,
            std::vector<std::uint32_t> &ancestors,
            Value &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &source = library.source;
            const auto format = tag0::type_format(source, owner);
            if (!format || tag0::type_extent(source, owner) != instance.size()) {
                return invalid(failure, "FF24 physics library value lacks its source extent or format");
            }
            Value value;
            value.type = owner;
            value.bytes = instance;
            const auto kind = *format & 31;
            const auto &name = source.types[owner].name;
            const bool relative = relative_layout(source, owner) != 0;
            if ((kind == 2 || kind == 4 || kind == 5) && instance.size() <= 8) {
                value.raw_scalar = scalar_bits(instance);
            } else if (!relative && (kind == 3 || kind == 6 || *format == 8)) {
                std::uint32_t target;
                if (!tag0::referenced_item(
                        source, std::uint32_t(instance.data() - source.data.data()), target, failure)) {
                    failure.message +=
                        std::format(" (TYPE {} {}, DATA +0x{:x})", owner, name, instance.data() - source.data.data());
                    return false;
                }
                value.reference = target;
            } else if (kind != 7 && kind != 8 && !relative) {
                failure = {"unsupported_content", "FF24 physics library value uses an unverified source format"};
                return false;
            }
            if (std::ranges::find(ancestors, owner) != ancestors.end()) {
                return invalid(failure, "FF24 physics library has a cyclic inline member declaration");
            }
            ancestors.push_back(owner);
            if (kind == 8 && *format >> 8) {
                const auto count = (*format >> 8) & 0xffffffffu;
                const auto element = tag0::type_related(source, owner);
                const auto stride = element ? tag0::type_extent(source, std::uint32_t(*element)) : std::nullopt;
                if (!element || !stride || !*stride || count > instance.size() / *stride) {
                    return invalid(failure, "FF24 physics library fixed array has an invalid source extent");
                }
                value.elements.reserve(std::size_t(count));
                for (std::size_t index = 0; index < count; ++index) {
                    Value element_value;
                    if (!read_value(library,
                            std::uint32_t(*element),
                            instance.subspan(index * *stride, std::size_t(*stride)),
                            ancestors,
                            element_value,
                            failure,
                            stop)) {
                        return false;
                    }
                    value.elements.push_back(std::move(element_value));
                }
                keep_range(library, value, std::size_t(count * *stride), instance.size());
            }
            std::vector<std::pair<std::size_t, std::size_t>> ranges;
            for (auto current = owner; current; current = source.types[current].parent) {
                const auto &type = source.types[current];
                for (std::size_t index = 0; index < type.members.size(); ++index) {
                    const auto &member = type.members[index];
                    const auto width = tag0::type_extent(source, member.type);
                    if (!width || member.offset > instance.size() || *width > instance.size() - member.offset) {
                        return invalid(failure, "FF24 physics library field lacks a verified source extent or format");
                    }
                    Field field;
                    field.declaring_type = current;
                    field.member = index;
                    if (!read_value(library,
                            member.type,
                            instance.subspan(member.offset, std::size_t(*width)),
                            ancestors,
                            field.value,
                            failure,
                            stop)) {
                        return false;
                    }
                    ranges.emplace_back(member.offset, member.offset + std::size_t(*width));
                    value.members.push_back(std::move(field));
                }
            }
            if (kind == 7) {
                std::ranges::sort(ranges);
                std::size_t end = 0;
                for (const auto &[begin, next] : ranges) {
                    if (begin > end) {
                        keep_range(library, value, end, begin);
                    }
                    end = (std::max)(end, next);
                }
                keep_range(library, value, end, instance.size());
            }
            ancestors.pop_back();
            output = std::move(value);
            return true;
        }

        /** @brief 按实际ITEM具体类型读取表面速度对象，同一ITEM只保存一次。 */
        bool read_surface(Library &library, std::uint32_t target, diagnostics::Failure &failure, std::stop_token stop) {
            if (std::ranges::find(library.objects, target, &ReferencedObject::item) != library.objects.end()) {
                return true;
            }
            const auto &source = library.source;
            const auto &item = source.items[target];
            const auto &type = source.types[item.type];
            struct MemberLayout {
                std::string_view name;
                std::size_t offset, bytes;
                std::uint64_t kind;
            };
            constexpr MemberLayout linear[] = {{"space", 24, 1, 4},
                {"projectMethod", 25, 1, 4},
                {"maxVelocityScale", 28, 4, 5},
                {"velocityMeasurePlane", 32, 16, 8},
                {"velocity", 48, 16, 8}};
            constexpr MemberLayout circular[] = {
                {"velocityIsLocalSpace", 24, 1, 2}, {"pivot", 32, 16, 8}, {"angularVelocity", 48, 16, 8}};
            if ((type.name != "hknpLinearSurfaceVelocity" && type.name != "hknpCircularSurfaceVelocity") ||
                type.extent != 64 || type.alignment != 16 || !type.parent ||
                source.types[type.parent].name != "hknpSurfaceVelocity") {
                failure = {"unsupported_content", "FF24 physics library surfaceVelocity concrete layout is unverified"};
                return false;
            }
            const auto &base = source.types[type.parent];
            if (base.extent != 24 || base.alignment != 8 || !base.members.empty() || !base.parent ||
                source.types[base.parent].name != "hkReferencedObject") {
                failure = {"unsupported_content", "FF24 physics library surfaceVelocity base layout is unverified"};
                return false;
            }
            const std::span<const MemberLayout> members = type.name == "hknpLinearSurfaceVelocity"
                ? std::span<const MemberLayout>(linear)
                : std::span<const MemberLayout>(circular);
            if (type.members.size() != members.size()) {
                failure = {"unsupported_content", "FF24 physics library surfaceVelocity member layout is unverified"};
                return false;
            }
            for (std::size_t index = 0; index < members.size(); ++index) {
                const auto &expected = members[index];
                const auto &actual = type.members[index];
                const auto format = tag0::type_format(source, actual.type);
                if (actual.name != expected.name || actual.offset != expected.offset ||
                    tag0::type_extent(source, actual.type) != expected.bytes || !format ||
                    (*format & 31) != expected.kind) {
                    failure = {
                        "unsupported_content", "FF24 physics library surfaceVelocity member layout is unverified"};
                    return false;
                }
                if (expected.kind == 8) {
                    const auto element = tag0::type_related(source, actual.type);
                    if (*format != 1064 || !element || tag0::type_extent(source, std::uint32_t(*element)) != 4 ||
                        (tag0::type_format(source, std::uint32_t(*element)).value_or(0) & 31) != 5) {
                        failure = {
                            "unsupported_content", "FF24 physics library surfaceVelocity vector layout is unverified"};
                        return false;
                    }
                }
            }
            if (!item.count) {
                return invalid(failure, "FF24 physics library surfaceVelocity ITEM has no DATA instance");
            }
            ReferencedObject object;
            if (!read_item(library, target, object, failure, stop)) {
                return false;
            }
            library.objects.push_back(std::move(object));
            return true;
        }

        bool read_name(const tag0::SourceDocument &source,
            std::size_t at,
            std::optional<std::string_view> &output,
            diagnostics::Failure &failure) {
            std::uint32_t target;
            if (!tag0::referenced_item(source, std::uint32_t(at), target, failure)) {
                return false;
            }
            if (target) {
                // 共享读取器已经核验字符串引用目标类型、范围与唯一结尾NUL。
                const auto &item = source.items[target];
                output =
                    std::string_view(reinterpret_cast<const char *>(source.data.data() + item.offset), item.count - 1);
            }
            return true;
        }

        bool read_list(
            Library &library, const ListLayout &layout, diagnostics::Failure &failure, std::stop_token stop) {
            const auto &source = library.source;
            if (source.types[source.items[library.root_item].type].name != layout.root) {
                return invalid(failure, "FF24 physics library branch does not match its TAG0 list root");
            }
            std::uint32_t values, crc32s, names = 0;
            if (!array_member(source, library.root_item, layout.values, values, failure) ||
                !array_member(source, library.root_item, layout.crc32s, crc32s, failure) ||
                (!layout.names.empty() && !array_member(source, library.root_item, layout.names, names, failure))) {
                return false;
            }
            const auto &value_item = source.items[values];
            const auto &crc_item = source.items[crc32s];
            const auto &name_item = source.items[names];
            if ((values && source.types[value_item.type].name != layout.entry_type) ||
                (crc32s &&
                    (tag0::type_extent(source, crc_item.type) != 4 || source.types[crc_item.type].name != "int")) ||
                (names &&
                    (source.types[name_item.type].name != "hkStringPtr" ||
                        tag0::type_extent(source, name_item.type) != 8)) ||
                crc_item.count != value_item.count || (!layout.names.empty() && name_item.count != value_item.count)) {
                return invalid(
                    failure, "FF24 physics library record, name, or CRC arrays disagree with their source layout");
            }
            const auto stride = std::size_t(tag0::type_extent(source, value_item.type).value_or(0));
            library.entries.reserve(value_item.count);
            std::vector<std::uint32_t> ancestors;
            for (std::uint32_t index = 0; index < value_item.count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto at = value_item.offset + std::size_t(index) * stride;
                Entry entry;
                entry.name_crc32 =
                    std::uint32_t(scalar_bits(source.data.subspan(crc_item.offset + std::size_t(index) * 4, 4)));
                if (!read_value(library,
                        value_item.type,
                        source.data.subspan(at, stride),
                        ancestors,
                        entry.value,
                        failure,
                        stop)) {
                    return false;
                }
                for (const auto &field : entry.value.members) {
                    const auto &type = source.types[field.declaring_type];
                    if (type.name == "hknpMaterial" && type.members[field.member].name == "surfaceVelocity" &&
                        field.value.reference && *field.value.reference &&
                        !read_surface(library, *field.value.reference, failure, stop)) {
                        return false;
                    }
                }
                if (names) {
                    if (!read_name(source, name_item.offset + std::size_t(index) * 8, entry.name, failure)) {
                        return false;
                    }
                } else {
                    ByteSpan name;
                    std::uint32_t name_type;
                    if (!tag0::member(source, values, index, "name", name, name_type, failure)) {
                        return false;
                    }
                    if (name.size() != 8 || source.types[name_type].name != "hkStringPtr") {
                        return invalid(failure, "FF24 material library name is not its source string reference");
                    }
                    if (!read_name(source, std::size_t(name.data() - source.data.data()), entry.name, failure)) {
                        return false;
                    }
                }
                library.entries.push_back(std::move(entry));
            }
            library.entries_item = values;
            library.names_item = names;
            library.crc32s_item = crc32s;
            return true;
        }

        bool read_reflection(Library &library, diagnostics::Failure &failure, std::stop_token stop) {
            const auto &source = library.source;
            const auto &root = source.items[library.root_item];
            const auto &root_type = source.types[root.type];
            if (root_type.name != "hkArray" || root_type.flags != 8 || root_type.extent != 16 || !root_type.related) {
                return invalid(failure, "FF24 reflection library root is not its source type array");
            }
            const auto &element = source.types[*root_type.related];
            if (element.flags != 6 || element.extent != 8 || !element.related ||
                source.types[*element.related].name != "hkReflect::Type") {
                return invalid(failure, "FF24 reflection library source element is not a TYPE reference");
            }
            std::uint32_t array;
            if (!tag0::referenced_item(source, root.offset, array, failure)) {
                return false;
            }
            const auto &item = source.items[array];
            if (array && (tag0::type_extent(source, item.type) != 8 || tag0::type_format(source, item.type) != 6)) {
                return invalid(failure, "FF24 reflection library array is not a source pointer array");
            }
            std::vector<bool> referenced(source.items.size());
            library.type_references.reserve(item.count);
            for (std::uint32_t index = 0; index < item.count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::uint32_t target;
                if (!tag0::referenced_item(source, item.offset + index * 8, target, failure)) {
                    return false;
                }
                if (!target || source.items[target].flags != 0x40000000u) {
                    return invalid(failure, "FF24 reflection library entry has no reflected TYPE target");
                }
                referenced[target] = true;
                library.type_references.push_back({target, source.items[target].type});
            }
            for (std::size_t index = 1; index < source.items.size(); ++index) {
                if (source.items[index].flags == 0x40000000u && !referenced[index]) {
                    return invalid(failure, "FF24 reflection library contains an unreferenced TYPE ITEM");
                }
            }
            library.entries_item = array;
            return true;
        }
    }

    std::uint32_t relative_layout(const tag0::SourceDocument &source, std::uint32_t type) {
        while (type) {
            const auto &entry = source.types[type];
            if (entry.name == "hkRelPtr" || entry.name == "hkRelArray" || entry.name == "hkRelArrayView") {
                return type;
            }
            if (!entry.members.empty() || !entry.parent ||
                tag0::type_extent(source, type) != tag0::type_extent(source, entry.parent)) {
                return 0;
            }
            type = entry.parent;
        }
        return 0;
    }

    bool read_item(Library &library,
        std::uint32_t item,
        ReferencedObject &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto &source = library.source;
        if (!item || item >= source.items.size()) {
            return invalid(failure, "FF24 physics ITEM index is outside its source table");
        }
        const auto &entry = source.items[item];
        const auto width = tag0::type_extent(source, entry.type);
        if (!width || !*width || entry.offset > source.data.size() ||
            entry.count > (source.data.size() - entry.offset) / *width) {
            return invalid(failure, "FF24 physics ITEM has no bounded source layout");
        }
        ReferencedObject object;
        object.item = item;
        std::vector<std::uint32_t> ancestors;
        for (std::uint32_t index = 0; index < entry.count; ++index) {
            Value value;
            if (!read_value(library,
                    entry.type,
                    source.data.subspan(entry.offset + std::size_t(index) * *width, std::size_t(*width)),
                    ancestors,
                    value,
                    failure,
                    stop)) {
                return false;
            }
            object.values.push_back(std::move(value));
        }
        output = std::move(object);
        return true;
    }

    bool read_source(
        ByteSpan header, ByteSpan payload, Library &output, diagnostics::Failure &failure, std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        Library library;
        if (header.size() != 24) {
            return invalid(failure, "FF24 physics library requires its original 24-byte header");
        }
        if (!u64(header, 0, library.key, failure) || !u32(header, 12, library.payload_bytes, failure) ||
            !u64(header, 16, library.payload_token, failure)) {
            return false;
        }
        std::ranges::copy(header.subspan(8, library.selectors.size()), library.selectors.begin());
        if (!library.payload_token || library.payload_bytes != payload.size() || payload.empty()) {
            return invalid(failure, "FF24 physics library payload is absent or disagrees with its source byte count");
        }
        const ListLayout *layout;
        if (library.selectors[1]) {
            library.branch = Branch::body_quality;
            layout = &body_quality;
        } else if (library.selectors[0]) {
            library.branch = Branch::material;
            layout = &material;
        } else if (library.selectors[2]) {
            library.branch = Branch::motion_properties;
            layout = &motion_properties;
        } else if (library.selectors[3]) {
            library.branch = Branch::reflection_type;
            layout = nullptr;
        } else {
            failure = {"unsupported_content", "FF24 physics library has no selected TAG0 branch"};
            return false;
        }
        const auto profile = layout ? tag0::Profile::physics_library : tag0::Profile::physics_reflection;
        if (!tag0::read_source(payload, profile, library.source, failure, stop)) {
            return false;
        }
        for (std::size_t index = 1; index < library.source.items.size(); ++index) {
            const auto &item = library.source.items[index];
            if (item.flags == 0x10000000u) {
                if (library.root_item || item.count != 1) {
                    return invalid(failure, "FF24 physics library TAG0 must declare one root instance");
                }
                library.root_item = std::uint32_t(index);
            }
        }
        if (!library.root_item) {
            return invalid(failure, "FF24 physics library TAG0 has no root instance");
        }
        const auto &item = library.source.items[library.root_item];
        const auto extent = *tag0::type_extent(library.source, item.type);
        std::vector<std::uint32_t> ancestors;
        if (!read_value(library,
                item.type,
                library.source.data.subspan(item.offset, std::size_t(extent)),
                ancestors,
                library.root_value,
                failure,
                stop)) {
            return false;
        }
        if (layout ? !read_list(library, *layout, failure, stop) : !read_reflection(library, failure, stop)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        library.payload = payload;
        output = std::move(library);
        return true;
    }

    bool read_record(const serialization::Memory &memory,
        std::size_t header,
        Library &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::array<std::uint8_t, asset_types[0].size> original;
        std::uint32_t size;
        std::optional<std::size_t> target;
        if (!memory.original_header(header, original, failure) || !u32(original, 12, size, failure) ||
            !memory.resolve(header + 16, size, target, failure)) {
            return false;
        }
        ByteSpan payload;
        if (target && !memory.bytes(*target, size, payload, failure)) {
            return false;
        }
        return read_source(original, payload, output, failure, stop);
    }
}
