#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "hlsl.hpp"
#include "toolchain_identity.hpp"
#include <array>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <wrl/client.h>
#include <dxcapi.h>
#include <spirv-tools/libspirv.hpp>
#include <spirv-tools/optimizer.hpp>
#include <climits>
#include <cstring>
#include <iterator>

namespace qcodex::shader {
    namespace {
        // Increment when QCoDex robustness, reflection interpretation or strip semantics
        // change without a corresponding dependency/option change. Disk schema is separate.
        constexpr std::string_view transformation_compatibility = "qcodex-transform:7";
        constexpr auto target_environment = SPV_ENV_VULKAN_1_3;
        constexpr std::array fixed_arguments{L"-spirv",
            L"-fspv-target-env=vulkan1.3",
            L"-fspv-reflect",
            L"-fvk-use-gl-layout",
            L"-Zpc",
            L"-HV",
            L"2021",
            L"-Gis",
            L"-O3"};
        constexpr std::array profiles{L"vs_6_6", L"ps_6_6", L"cs_6_6"};
        std::string compatibility_identity() {
            std::string identity(toolchain_identity);
            identity.append(transformation_compatibility);
            identity += ";spv-env:" + std::to_string(target_environment);
            for (const auto argument : fixed_arguments) {
                identity += ';';
                for (const auto character : std::wstring_view(argument)) {
                    identity += static_cast<char>(character);
                }
            }
            for (const auto profile : profiles) {
                identity += ';';
                for (const auto character : std::wstring_view(profile)) {
                    identity += static_cast<char>(character);
                }
            }
            return identity;
        }
        bool checked(HRESULT value, localization::Text operation, diagnostics::Failure &operation_failure) {
            if (FAILED(value)) {
                operation_failure = diagnostics::Failure{"hlsl_compiler_failed",
                    operation + ": HRESULT " + std::to_string(static_cast<std::uint32_t>(value))};
                return false;
            }
            return true;
        }
        bool wide(std::string_view text, std::wstring &operation_output, diagnostics::Failure &operation_failure) {
            if (text.size() > INT_MAX) {
                operation_failure = diagnostics::Failure{"invalid_shader_request",
                    qcodex::localization::message("message.hlsl.shader_identifier_is_too_long")};
                return false;
            }
            const auto count = MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
            if (!count) {
                operation_failure = diagnostics::Failure{"invalid_shader_request",
                    qcodex::localization::message("message.hlsl.shader_identifiers_must_be_utf_8")};
                return false;
            }
            std::wstring out(count, L'\0');
            MultiByteToWideChar(
                CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), out.data(), count);
            operation_output = std::move(out);
            return true;
        }
        void field(std::string &target, std::string_view value) {
            target += std::to_string(value.size());
            target += ':';
            target.append(value);
        }
    } // namespace
    std::string_view compiler_revision() {
        static const auto identity = compatibility_identity();
        return identity;
    }
    bool request_identity(std::string_view source_sha256,
        std::string_view entry,
        Stage stage,
        std::string &operation_output,
        diagnostics::Failure &operation_failure) {
        std::string key;
        field(key, compiler_revision());
        field(key, source_sha256);
        field(key, entry);
        field(key, std::to_string(static_cast<int>(stage)));
        return crypto::sha256(std::as_bytes(std::span(key)), operation_output, operation_failure);
    }

    bool prepare_request(Request request,
        PreparedRequest &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        std::shared_ptr<const Source> source) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!request.source || request.source->empty() || request.entry_point.empty()) {
            failure = diagnostics::Failure{"invalid_shader_request",
                localization::message("message.cache.hlsl_source_and_entry_point_are_required")};
            return false;
        }
        if (!source || (source->text != request.source && *source->text != *request.source)) {
            auto prepared = std::make_shared<Source>();
            prepared->text = std::move(request.source);
            if (!crypto::sha256(std::as_bytes(std::span(*prepared->text)), prepared->sha256, failure, cancel)) {
                return false;
            }
            source = std::move(prepared);
        }
        request.source = source->text;
        PreparedRequest prepared{std::move(source), std::move(request), {}};
        if (!request_identity(
                prepared.source->sha256, prepared.request.entry_point, prepared.request.stage, prepared.key, failure)) {
            return false;
        }
        output = std::move(prepared);
        return true;
    }
    bool compile(const Request &request,
        Artifact &output,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        const Progress &progress) {
        PreparedRequest prepared;
        if (!prepare_request(request, prepared, failure, cancel)) {
            return false;
        }
        return compile_prepared(prepared, output, failure, cancel, progress);
    }

    bool compile_prepared(const PreparedRequest &prepared,
        Artifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const Progress &progress) {
        const auto &request = prepared.request;
        const auto &source = *prepared.source->text;
        QCODEX_MEASURE_SCOPE(Shader::Compile);
        const auto phase = [&](Phase value, diagnostics::Failure &phase_failure) -> bool {
            if ((cancel).stop_requested()) {
                phase_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (progress) {
                progress(value);
            }
            return true;
        };
        if (source.empty() || request.entry_point.empty()) {
            operation_failure = diagnostics::Failure{"invalid_shader_request",
                qcodex::localization::message("message.cache.hlsl_source_and_entry_point_are_required")};
            return false;
        }
        if (!phase(Phase::preparing, operation_failure)) {
            return false;
        }

        Microsoft::WRL::ComPtr<IDxcCompiler3> compiler;
        if (!checked(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler)),
                qcodex::localization::message("message.hlsl.create_dxc_compiler"),
                operation_failure)) {
            return false;
        }

        std::wstring entry;
        if (!wide(request.entry_point, entry, operation_failure)) {
            return false;
        }
        std::wstring name;
        if (!wide(request.source_name.empty() ? "shader.hlsl" : request.source_name, name, operation_failure)) {
            return false;
        }
        const auto profile = profiles[request.stage == Stage::vertex ? 0 : request.stage == Stage::fragment ? 1 : 2];
        const std::wstring entry_name = L"-fspv-entrypoint-name=" + entry;
        std::vector<const wchar_t *> args{name.c_str(), L"-E", entry.c_str(), L"-T", profile};
        args.insert(args.end(), fixed_arguments.begin(), fixed_arguments.end());
        args.push_back(entry_name.c_str());
        const DxcBuffer input{source.data(), source.size(), DXC_CP_UTF8};
        Microsoft::WRL::ComPtr<IDxcResult> result;
        if (!phase(Phase::compiling, operation_failure)) {
            return false;
        }

        {
            QCODEX_MEASURE_SCOPE(Shader::Dxc);
            if (!checked(compiler->Compile(
                             &input, args.data(), static_cast<UINT32>(std::size(args)), nullptr, IID_PPV_ARGS(&result)),
                    "Compile HLSL",
                    operation_failure)) {
                return false;
            }
        }
        Microsoft::WRL::ComPtr<IDxcBlobUtf8> errors;
        if (!checked(result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr),
                qcodex::localization::message("message.hlsl.read_hlsl_diagnostics"),
                operation_failure)) {
            return false;
        }

        HRESULT status;
        if (!checked(result->GetStatus(&status),
                qcodex::localization::message("message.hlsl.read_hlsl_status"),
                operation_failure)) {
            return false;
        }

        if (FAILED(status)) {
            operation_failure = diagnostics::Failure{"invalid_hlsl",
                errors ? std::string(request.entry_point) + " " +
                        std::string(errors->GetStringPointer(), errors->GetStringLength())
                       : qcodex::localization::message("message.hlsl.dxc_compilation_failed")};
            return false;
        }
        if (!phase(Phase::extracting, operation_failure)) {
            return false;
        }

        Microsoft::WRL::ComPtr<IDxcBlob> object;
        if (!checked(result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr),
                qcodex::localization::message("message.hlsl.read_spir_v_output"),
                operation_failure)) {
            return false;
        }

        if (!object || !object->GetBufferSize() || object->GetBufferSize() % 4) {
            operation_failure = diagnostics::Failure{
                "invalid_spirv", qcodex::localization::message("message.hlsl.dxc_returned_no_complete_spir_v_words")};
            return false;
        }
        Artifact artifact;
        artifact.spirv.resize(object->GetBufferSize() / 4);
        std::memcpy(artifact.spirv.data(), object->GetBufferPointer(), object->GetBufferSize());

        if (!phase(Phase::robustness, operation_failure)) {
            return false;
        }
        // Match the existing shader path's bounded buffer/internal-array access.
        // Image fetch bounds belong to the HLSL resource helpers, not this pass.
        std::string robustness_diagnostics;
        spvtools::Optimizer robustness(target_environment);
        robustness.SetMessageConsumer([&](auto, const char *, const spv_position_t &at, std::string message) {
            robustness_diagnostics += std::to_string(at.index) + ": " + message + "\n";
        });
        robustness.RegisterPass(spvtools::CreateGraphicsRobustAccessPass());
        std::vector<std::uint32_t> bounded;
        {
            QCODEX_MEASURE_SCOPE(Shader::Robustness);
            if (!robustness.Run(artifact.spirv.data(), artifact.spirv.size(), &bounded)) {
                operation_failure = diagnostics::Failure{"shader_lowering_failed", robustness_diagnostics};
                return false;
            }
        }
        artifact.spirv = std::move(bounded);

        if (!phase(Phase::validating, operation_failure)) {
            return false;
        }

        spvtools::SpirvTools validator(target_environment);
        std::string diagnostics;
        validator.SetMessageConsumer([&](auto, const char *, const spv_position_t &at, std::string message) {
            diagnostics += std::to_string(at.index) + ": " + message + "\n";
        });
        {
            QCODEX_MEASURE_SCOPE(Shader::Validate);
            if (!validator.Validate(artifact.spirv)) {
                operation_failure = diagnostics::Failure{"invalid_spirv", diagnostics};
                return false;
            }
        }
        if (!phase(Phase::reflecting, operation_failure)) {
            return false;
        }

        {
            QCODEX_MEASURE_SCOPE(Shader::Reflect);
            if (!reflect_spirv(
                    artifact.spirv, request.entry_point, request.stage, artifact.reflection, operation_failure)) {
                return false;
            }
        }

        if (!phase(Phase::stripping, operation_failure)) {
            return false;
        }
        // Keep HLSL type/semantic metadata in Reflection, not in the device module.
        // These non-executing decorations otherwise require Google device extensions.
        spvtools::Optimizer runtime(target_environment);
        runtime.SetMessageConsumer([&](auto, const char *, const spv_position_t &at, std::string message) {
            diagnostics += std::to_string(at.index) + ": " + message + "\n";
        });
        runtime.RegisterPass(spvtools::CreateStripReflectInfoPass());
        std::vector<std::uint32_t> executable;
        {
            QCODEX_MEASURE_SCOPE(Shader::StripReflection);
            if (!runtime.Run(artifact.spirv.data(), artifact.spirv.size(), &executable)) {
                operation_failure = diagnostics::Failure{"shader_lowering_failed", diagnostics};
                return false;
            }
        }
        artifact.spirv = std::move(executable);
        if (!phase(Phase::validating, operation_failure)) {
            return false;
        }
        {
            QCODEX_MEASURE_SCOPE(Shader::Validate);
            if (!validator.Validate(artifact.spirv)) {
                operation_failure = diagnostics::Failure{"invalid_spirv", diagnostics};
                return false;
            }
        }
        artifact.source_sha256 = prepared.source->sha256;
        artifact.key = prepared.key;
        if (!crypto::sha256(
                std::as_bytes(std::span(artifact.spirv)), artifact.module_hash, operation_failure, cancel)) {
            return false;
        }
        artifact.compiler = compiler_revision();
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        QCODEX_MEASURE_COUNT(Shader::SourceBytes, source.size());
        QCODEX_MEASURE_COUNT(Shader::SpirvWords, artifact.spirv.size());
        operation_output = std::move(artifact);
        return true;
    }
} // namespace qcodex::shader
