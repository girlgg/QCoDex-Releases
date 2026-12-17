#include <format>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/vulkan/context.hpp>
#include <Windows.h>
#include "gpu_measurement.hpp"
#include "memory_allocator.hpp"
#include "driver_cache.hpp"
#include <algorithm>
#include <cstring>
#include <utility>

namespace qcodex::vulkan {
    Error::Error(std::string operation, VkResult result)
        : std::runtime_error(operation + " (VkResult " + std::to_string(result) + ")"), result_code(result) {}
    void check(VkResult result, std::string operation) {
        if (result != VK_SUCCESS) {
            throw Error(operation, result);
        }
    }
    namespace {
        class VulkanCategory final : public std::error_category {
        public:
            const char *name() const noexcept override {
                return "vulkan";
            }
            std::string message(int value) const override {
                return "VkResult " + std::to_string(value);
            }
        };
        const VulkanCategory vulkan_category;
    }
    diagnostics::Failure failure(const Error &error) {
        return {"vulkan_error",
            error.what(),
            diagnostics::FailureKind::error,
            std::error_code(static_cast<int>(error.result()), vulkan_category)};
    }
    bool status(VkResult result, localization::Text operation, diagnostics::Failure &operation_failure) {
        if (result != VK_SUCCESS) {
            operation_failure = diagnostics::Failure{"vulkan_error",
                localization::message("message.context.vulkan_result", {std::move(operation), std::to_string(result)}),
                diagnostics::FailureKind::error,
                std::error_code(static_cast<int>(result), vulkan_category)};
            return false;
        }
        return true;
    }
    void ValidationLog::append(ValidationMessage message) {
        const std::lock_guard lock(mutex);
        validation_messages.push_back(std::move(message));
    }
    std::vector<ValidationMessage> ValidationLog::messages() const {
        const std::lock_guard lock(mutex);
        return validation_messages;
    }
    namespace {
        VKAPI_ATTR VkBool32 VKAPI_CALL debug_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
            VkDebugUtilsMessageTypeFlagsEXT,
            const VkDebugUtilsMessengerCallbackDataEXT *data,
            void *user) {
            auto *log = static_cast<ValidationLog *>(user);
            try {
                log->append({(severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0,
                    data->pMessageIdName ? data->pMessageIdName : "",
                    data->pMessage ? data->pMessage : ""});
            } catch (...) {
                OutputDebugStringA("QCoDex Vulkan validation message could not be recorded\n");
            }
            return VK_FALSE;
        }
        template<class T> T required(PFN_vkVoidFunction function, const char *name) {
            if (!function) {
                throw Error(std::format("Missing Vulkan function: {0}", name), VK_ERROR_INITIALIZATION_FAILED);
            }
            return reinterpret_cast<T>(function);
        }
    } // namespace
    struct Context::Impl {
        HMODULE loader = nullptr;
        PFN_vkGetInstanceProcAddr get_instance = nullptr;
        PFN_vkDestroyInstance destroy_instance = nullptr;
        PFN_vkDestroyDebugUtilsMessengerEXT destroy_messenger = nullptr;
        VkInstance instance = VK_NULL_HANDLE;
        VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
        VkPhysicalDevice physical = VK_NULL_HANDLE;
        VkDevice device = VK_NULL_HANDLE;
        VkQueue queue = VK_NULL_HANDLE;
        std::uint32_t family = 0;
        DeviceInfo info;
        DeviceApi api;
        bool host_query_reset = false;
        std::unique_ptr<GpuMeasurement> measurement;
        std::shared_ptr<ValidationLog> log;
        std::unique_ptr<DriverCache> driver_cache;
        std::uint32_t driver_version = 0;
        std::array<std::uint8_t, VK_UUID_SIZE> pipeline_uuid{};
        mutable std::recursive_mutex submission_mutex;
        std::shared_ptr<memory::Budget> cpu_memory;
        std::unique_ptr<MemoryAllocator> allocator;
        ~Impl() {
            if (device && api.vkDestroyDevice) {
                if (api.vkDeviceWaitIdle) {
                    api.vkDeviceWaitIdle(device);
                }
                if (measurement && measurement->generation == qcodex::measurement::detail::generation.load() &&
                    qcodex::measurement::detail::recording.load() && tracy::GetProfiler().IsConnected()) {
                    TracyVkCollectHost(measurement->context);
                }
                measurement.reset();
                driver_cache.reset();
                allocator.reset();
                api.vkDestroyDevice(device, nullptr);
            }
            if (messenger && destroy_messenger) {
                destroy_messenger(instance, messenger, nullptr);
            }
            if (instance && destroy_instance) {
                destroy_instance(instance, nullptr);
            }
            if (loader) {
                FreeLibrary(loader);
            }
        }
        template<class T> T global(const char *name) {
            return required<T>(get_instance(nullptr, name), name);
        }
        template<class T> T instance_function(const char *name) {
            return required<T>(get_instance(instance, name), name);
        }
    };

    Context::Context(Options options) : impl(std::make_unique<Impl>()) {
        QCODEX_MEASURE_SCOPE(Vulkan::CreateContext);
        auto &self = *impl;
        if (!options.cpu_memory) {
            throw std::invalid_argument("A Vulkan context requires the application CPU memory account");
        }
        self.cpu_memory = options.cpu_memory;
        self.log = options.validation_log ? std::move(options.validation_log) : std::make_shared<ValidationLog>();
        self.loader = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!self.loader) {
            throw Error("The Windows Vulkan loader is unavailable", VK_ERROR_INITIALIZATION_FAILED);
        }
        self.get_instance =
            reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(self.loader, "vkGetInstanceProcAddr"));
        if (!self.get_instance) {
            throw Error("The Vulkan loader has no vkGetInstanceProcAddr", VK_ERROR_INITIALIZATION_FAILED);
        }
        const auto enumerate_layers =
            self.global<PFN_vkEnumerateInstanceLayerProperties>("vkEnumerateInstanceLayerProperties");
        const auto enumerate_extensions =
            self.global<PFN_vkEnumerateInstanceExtensionProperties>("vkEnumerateInstanceExtensionProperties");
        std::uint32_t count = 0;
        check(enumerate_extensions(nullptr, &count, nullptr), "Enumerate instance extensions");
        std::vector<VkExtensionProperties> extensions(count);
        check(enumerate_extensions(nullptr, &count, extensions.data()), "Enumerate instance extensions");
        const auto supports = [&](const char *name) {
            return std::ranges::any_of(extensions, [=](const auto &item) {
                return std::strcmp(item.extensionName, name) == 0;
            });
        };
        std::vector<const char *> enabled;
        const bool surface_queries = options.presentation && supports(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
        const bool surface_khr = surface_queries && supports(VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
        const bool surface_ext = surface_queries && supports(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
        if (options.presentation) {
            enabled = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
            if (surface_khr || surface_ext) {
                enabled.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
            }
            if (surface_khr) {
                enabled.push_back(VK_KHR_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
            }
            if (surface_ext) {
                enabled.push_back(VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
            }
        }
        for (const auto *extension : enabled) {
            if (!supports(extension)) {
                throw Error(std::format("Required Vulkan extension unavailable: {0}", extension),
                    VK_ERROR_INITIALIZATION_FAILED);
            }
        }
        if (supports(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
            enabled.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        }
        const char *layer = "VK_LAYER_KHRONOS_validation";
        if (options.validation) {
            check(enumerate_layers(&count, nullptr), "Enumerate validation layers");
            std::vector<VkLayerProperties> layers(count);
            check(enumerate_layers(&count, layers.data()), "Enumerate validation layers");
            if (!std::ranges::any_of(layers, [&](const auto &item) {
                return std::strcmp(item.layerName, layer) == 0;
            })) {
                throw Error("Requested VK_LAYER_KHRONOS_validation is unavailable", VK_ERROR_INITIALIZATION_FAILED);
            }
            if (!supports(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
                throw Error("Validation needs VK_EXT_debug_utils", VK_ERROR_INITIALIZATION_FAILED);
            }
            enabled.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
        }
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "QCoDex";
        app.applicationVersion = VK_MAKE_API_VERSION(0, 0, 1, 0);
        app.pEngineName = "QCoDex native Vulkan";
        app.apiVersion = VK_API_VERSION_1_3;
        VkDebugUtilsMessengerCreateInfoEXT debug{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        debug.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
            VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        debug.pfnUserCallback = debug_message;
        debug.pUserData = self.log.get();
        // Synchronization validation is enabled explicitly, in addition to core checks.
        VkValidationFeatureEnableEXT feature = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
        VkValidationFeaturesEXT validation{VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
        validation.enabledValidationFeatureCount = 1;
        validation.pEnabledValidationFeatures = &feature;
        validation.pNext = &debug;
        VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        create.pApplicationInfo = &app;
        create.enabledExtensionCount = static_cast<std::uint32_t>(enabled.size());
        create.ppEnabledExtensionNames = enabled.data();
        if (options.validation) {
            create.enabledLayerCount = 1;
            create.ppEnabledLayerNames = &layer;
            create.pNext = &validation;
        } else if (options.debug_annotations && supports(VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) {
            create.pNext = &debug;
        }
        check(self.global<PFN_vkCreateInstance>("vkCreateInstance")(&create, nullptr, &self.instance),
            "Create Vulkan instance");
        self.destroy_instance = self.instance_function<PFN_vkDestroyInstance>("vkDestroyInstance");
        if (options.validation) {
            self.destroy_messenger =
                self.instance_function<PFN_vkDestroyDebugUtilsMessengerEXT>("vkDestroyDebugUtilsMessengerEXT");
            check(self.instance_function<PFN_vkCreateDebugUtilsMessengerEXT>("vkCreateDebugUtilsMessengerEXT")(
                      self.instance, &debug, nullptr, &self.messenger),
                "Create validation messenger");
        }
        auto enumerate_devices = self.instance_function<PFN_vkEnumeratePhysicalDevices>("vkEnumeratePhysicalDevices");
        check(enumerate_devices(self.instance, &count, nullptr), "Enumerate Vulkan devices");
        std::vector<VkPhysicalDevice> devices(count);
        check(enumerate_devices(self.instance, &count, devices.data()), "Enumerate Vulkan devices");
        const auto properties =
            self.instance_function<PFN_vkGetPhysicalDeviceProperties2>("vkGetPhysicalDeviceProperties2");
        const auto families = self.instance_function<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
            "vkGetPhysicalDeviceQueueFamilyProperties");
        const auto present = options.presentation
            ? self.instance_function<PFN_vkGetPhysicalDeviceWin32PresentationSupportKHR>(
                  "vkGetPhysicalDeviceWin32PresentationSupportKHR")
            : nullptr;
        const auto candidate_features =
            self.instance_function<PFN_vkGetPhysicalDeviceFeatures2>("vkGetPhysicalDeviceFeatures2");
        const auto candidate_extensions =
            self.instance_function<PFN_vkEnumerateDeviceExtensionProperties>("vkEnumerateDeviceExtensionProperties");
        std::string rejection =
            options.device_uuid ? "No device matches the requested UUID" : "No Vulkan physical device is available";
        int best_score = -1;
        for (const auto physical : devices) {
            VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
            VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
            props.pNext = &id;
            properties(physical, &props);
            if (options.device_uuid && std::memcmp(options.device_uuid->data(), id.deviceUUID, VK_UUID_SIZE)) {
                continue;
            }
            rejection = std::string(props.properties.deviceName) + ": Vulkan 1.3 is required";
            if (props.properties.apiVersion < VK_API_VERSION_1_3) {
                continue;
            }
            VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
            VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
            features.pNext = &features13;
            candidate_features(physical, &features);
            rejection = std::string(props.properties.deviceName) + ": missing required ";
            if (!features13.dynamicRendering) {
                rejection += "dynamicRendering";
                continue;
            }
            if (!features13.shaderDemoteToHelperInvocation) {
                rejection += "shaderDemoteToHelperInvocation";
                continue;
            }
            if (!features.features.sampleRateShading) {
                rejection += "sampleRateShading";
                continue;
            }
            if (!features.features.independentBlend) {
                rejection += "independentBlend";
                continue;
            }
            if (options.presentation) {
                std::uint32_t extension_count = 0;
                check(candidate_extensions(physical, nullptr, &extension_count, nullptr),
                    "Enumerate candidate extensions");
                std::vector<VkExtensionProperties> candidate(extension_count);
                check(candidate_extensions(physical, nullptr, &extension_count, candidate.data()),
                    "Enumerate candidate extensions");
                if (!std::ranges::any_of(candidate, [](const auto &item) {
                    return std::strcmp(item.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
                })) {
                    rejection += "VK_KHR_swapchain";
                    continue;
                }
            }
            rejection = std::string(props.properties.deviceName) +
                ": no graphics/compute queue with requested presentation support";
            std::uint32_t family_count = 0;
            families(physical, &family_count, nullptr);
            std::vector<VkQueueFamilyProperties> available(family_count);
            families(physical, &family_count, available.data());
            const auto required_flags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
            for (std::uint32_t index = 0; index < family_count; ++index) {
                if ((available[index].queueFlags & required_flags) != required_flags || !available[index].queueCount ||
                    (present && !present(physical, index))) {
                    continue;
                }
                const auto score = props.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 100 : 10;
                if (score <= best_score) {
                    continue;
                }
                best_score = score;
                self.physical = physical;
                self.family = index;
                self.info = {props.properties.deviceName,
                    {},
                    props.properties.apiVersion,
                    props.properties.vendorID,
                    props.properties.deviceID};
                self.info.limits = props.properties.limits;
                self.info.timestamp_valid_bits = available[index].timestampValidBits;
                self.driver_version = props.properties.driverVersion;
                std::memcpy(self.pipeline_uuid.data(), props.properties.pipelineCacheUUID, VK_UUID_SIZE);
                std::memcpy(self.info.uuid.data(), id.deviceUUID, VK_UUID_SIZE);
            }
        }
        if (!self.physical) {
            throw Error(rejection, VK_ERROR_INITIALIZATION_FAILED);
        }
        const auto enumerate_device_extensions =
            self.instance_function<PFN_vkEnumerateDeviceExtensionProperties>("vkEnumerateDeviceExtensionProperties");
        check(
            enumerate_device_extensions(self.physical, nullptr, &count, nullptr), "Enumerate Vulkan device extensions");
        std::vector<VkExtensionProperties> device_extensions(count);
        check(enumerate_device_extensions(self.physical, nullptr, &count, device_extensions.data()),
            "Enumerate Vulkan device extensions");
        const auto device_supports = [&](const char *name) {
            return std::ranges::any_of(device_extensions, [&](const auto &value) {
                return std::strcmp(name, value.extensionName) == 0;
            });
        };
        const bool external_extensions = device_supports(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME) &&
            device_supports(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
        if (external_extensions) {
            VkPhysicalDeviceExternalBufferInfo input{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
            input.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            input.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
            VkExternalBufferProperties buffer_properties{VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
            self.instance_function<PFN_vkGetPhysicalDeviceExternalBufferProperties>(
                "vkGetPhysicalDeviceExternalBufferProperties")(self.physical, &input, &buffer_properties);
            VkPhysicalDeviceExternalSemaphoreInfo semaphore_input{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO};
            semaphore_input.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
            VkExternalSemaphoreProperties semaphore_properties{VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};
            self.instance_function<PFN_vkGetPhysicalDeviceExternalSemaphoreProperties>(
                "vkGetPhysicalDeviceExternalSemaphoreProperties")(
                self.physical, &semaphore_input, &semaphore_properties);
            self.info.external_interop = (buffer_properties.externalMemoryProperties.externalMemoryFeatures &
                                             VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) &&
                (semaphore_properties.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT);
        }
        const bool ray_extensions = device_supports(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
            device_supports(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
        VkPhysicalDeviceRayQueryFeaturesKHR supported_query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
        VkPhysicalDeviceAccelerationStructureFeaturesKHR supported_as{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
        if (ray_extensions) {
            if (device_supports(VK_KHR_RAY_QUERY_EXTENSION_NAME)) {
                supported_as.pNext = &supported_query;
            }
        }
        VkPhysicalDeviceVulkan12Features supported12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        if (ray_extensions) {
            supported12.pNext = &supported_as;
        }
        VkPhysicalDeviceVulkan13Features supported13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        supported.pNext = &supported13;
        supported13.pNext = &supported12;
        const char *maintenance = nullptr;
        if (surface_khr && device_supports(VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME)) {
            maintenance = VK_KHR_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME;
        } else if (surface_ext && device_supports(VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME)) {
            maintenance = VK_EXT_SWAPCHAIN_MAINTENANCE_1_EXTENSION_NAME;
        }
        VkPhysicalDeviceSwapchainMaintenance1FeaturesKHR swapchain_features{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SWAPCHAIN_MAINTENANCE_1_FEATURES_KHR};
        if (maintenance) {
            swapchain_features.pNext = supported.pNext;
            supported.pNext = &swapchain_features;
        }
        self.instance_function<PFN_vkGetPhysicalDeviceFeatures2>("vkGetPhysicalDeviceFeatures2")(
            self.physical, &supported);
        self.info.features = supported.features;
        if (!supported13.dynamicRendering || !supported13.shaderDemoteToHelperInvocation ||
            !supported.features.sampleRateShading || !supported.features.independentBlend) {
            throw Error(
                "Vulkan dynamic rendering, shader demote, sample-rate shading and independent blending are required",
                VK_ERROR_INITIALIZATION_FAILED);
        }
        VkPhysicalDeviceVulkan13Features enabled13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        enabled13.dynamicRendering = VK_TRUE;
        enabled13.shaderDemoteToHelperInvocation = VK_TRUE;
        VkPhysicalDeviceVulkan12Features enabled12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        enabled12.hostQueryReset = supported12.hostQueryReset;
        self.host_query_reset = supported12.hostQueryReset;
        VkPhysicalDeviceAccelerationStructureFeaturesKHR enabled_as{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
        VkPhysicalDeviceRayQueryFeaturesKHR enabled_query{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
        std::vector<const char *> enabled_device_extensions;
        const bool heap_budgets = device_supports(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
        if (heap_budgets) {
            enabled_device_extensions.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
        }
        if (options.presentation) {
            enabled_device_extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        }
        if (self.info.external_interop) {
            enabled_device_extensions.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
            enabled_device_extensions.push_back(VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME);
        }
        enabled13.pNext = &enabled12;
        self.info.rays.acceleration_structure =
            ray_extensions && supported_as.accelerationStructure && supported12.bufferDeviceAddress;
        self.info.rays.ray_query = self.info.rays.acceleration_structure && supported_query.rayQuery;
        if (self.info.rays.acceleration_structure) {
            enabled12.bufferDeviceAddress = VK_TRUE;
            enabled12.pNext = &enabled_as;
            enabled_as.accelerationStructure = VK_TRUE;
            enabled_device_extensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
            enabled_device_extensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
            if (self.info.rays.ray_query) {
                enabled_as.pNext = &enabled_query;
                enabled_query.rayQuery = VK_TRUE;
                enabled_device_extensions.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
            }
            VkPhysicalDeviceProperties2 ray_properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
            ray_properties.pNext = &self.info.rays.limits;
            properties(self.physical, &ray_properties);
            self.info.rays.limits.pNext = nullptr;
        }
        float priority = 1;
        VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queue.queueFamilyIndex = self.family;
        queue.queueCount = 1;
        queue.pQueuePriorities = &priority;
        VkDeviceCreateInfo device{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        device.pNext = &enabled13;
        if (maintenance && swapchain_features.swapchainMaintenance1) {
            enabled_device_extensions.push_back(maintenance);
            swapchain_features.pNext = &enabled13;
            device.pNext = &swapchain_features;
            self.info.present_fences = true;
        }
        device.queueCreateInfoCount = 1;
        device.pQueueCreateInfos = &queue;
        device.enabledExtensionCount = static_cast<std::uint32_t>(enabled_device_extensions.size());
        device.ppEnabledExtensionNames = enabled_device_extensions.data();
        VkPhysicalDeviceFeatures enabled_features{};
        enabled_features.sampleRateShading = VK_TRUE;
        enabled_features.independentBlend = VK_TRUE;
        enabled_features.fillModeNonSolid = supported.features.fillModeNonSolid;
        enabled_features.samplerAnisotropy = supported.features.samplerAnisotropy;
        enabled_features.depthClamp = supported.features.depthClamp;
        enabled_features.shaderStorageImageExtendedFormats = supported.features.shaderStorageImageExtendedFormats;
        enabled_features.fragmentStoresAndAtomics = supported.features.fragmentStoresAndAtomics;
        // 标准累积写入者的片元 PrimitiveId 需要 Geometry capability；不创建几何着色阶段。
        enabled_features.geometryShader = supported.features.geometryShader;
        enabled_features.vertexPipelineStoresAndAtomics = supported.features.vertexPipelineStoresAndAtomics;
        enabled_features.dualSrcBlend = supported.features.dualSrcBlend;
        enabled_features.shaderClipDistance = supported.features.shaderClipDistance;
        enabled_features.shaderCullDistance = supported.features.shaderCullDistance;
        self.info.features = enabled_features;
        device.pEnabledFeatures = &enabled_features;
        check(
            self.instance_function<PFN_vkCreateDevice>("vkCreateDevice")(self.physical, &device, nullptr, &self.device),
            "Create native Vulkan device");
        const auto get_device = self.instance_function<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr");
#define QCODEX_VK_DEVICE(name) self.api.name = required<PFN_##name>(get_device(self.device, #name), #name);
#include <qcodex/vulkan/functions.inc>
#undef QCODEX_VK_DEVICE
        if (self.info.rays.acceleration_structure) {
#define QCODEX_VK_RAY(name) self.api.name = required<PFN_##name>(get_device(self.device, #name), #name);
            QCODEX_VK_RAY(vkCreateAccelerationStructureKHR)
            QCODEX_VK_RAY(vkDestroyAccelerationStructureKHR)
            QCODEX_VK_RAY(vkGetAccelerationStructureBuildSizesKHR)
            QCODEX_VK_RAY(vkCmdBuildAccelerationStructuresKHR)
            QCODEX_VK_RAY(vkGetAccelerationStructureDeviceAddressKHR)
#undef QCODEX_VK_RAY
        }
        if (options.validation || options.debug_annotations) {
            self.api.vkSetDebugUtilsObjectNameEXT = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(
                get_device(self.device, "vkSetDebugUtilsObjectNameEXT"));
            self.api.vkCmdBeginDebugUtilsLabelEXT = reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(
                get_device(self.device, "vkCmdBeginDebugUtilsLabelEXT"));
            self.api.vkCmdEndDebugUtilsLabelEXT =
                reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(get_device(self.device, "vkCmdEndDebugUtilsLabelEXT"));
        }
        if (self.info.external_interop) {
            self.api.vkGetMemoryWin32HandleKHR = required<PFN_vkGetMemoryWin32HandleKHR>(
                get_device(self.device, "vkGetMemoryWin32HandleKHR"), "vkGetMemoryWin32HandleKHR");
            self.api.vkGetSemaphoreWin32HandleKHR = required<PFN_vkGetSemaphoreWin32HandleKHR>(
                get_device(self.device, "vkGetSemaphoreWin32HandleKHR"), "vkGetSemaphoreWin32HandleKHR");
        }
        self.api.vkGetDeviceQueue(self.device, self.family, 0, &self.queue);
        self.allocator = std::make_unique<MemoryAllocator>(self.instance,
            self.physical,
            self.device,
            self.get_instance,
            get_device,
            self.info.rays.acceleration_structure,
            heap_budgets,
            options);
        self.driver_cache = std::make_unique<DriverCache>(self.device,
            self.api,
            self.info,
            self.driver_version,
            self.pipeline_uuid,
            std::move(options.pipeline_cache),
            options.cpu_memory);
    }

    Context::~Context() = default;
    bool Context::save_pipeline_cache(diagnostics::Failure &failure) const {
        return impl->driver_cache->save_pipeline_cache(failure);
    }
    VkResult Context::create_graphics_pipeline(const VkGraphicsPipelineCreateInfo &create, VkPipeline &output) const {
        return impl->driver_cache->create_graphics_pipeline(create, output);
    }
    VkResult Context::create_compute_pipeline(const VkComputePipelineCreateInfo &create, VkPipeline &output) const {
        return impl->driver_cache->create_compute_pipeline(create, output);
    }
    void Context::name_object(VkObjectType type, std::uint64_t handle, const char *name) const {
        if (!impl->api.vkSetDebugUtilsObjectNameEXT || !handle) {
            return;
        }
        VkDebugUtilsObjectNameInfoEXT info{VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT};
        info.objectType = type;
        info.objectHandle = handle;
        info.pObjectName = name;
        check(impl->api.vkSetDebugUtilsObjectNameEXT(impl->device, &info), "Name Vulkan diagnostic object");
    }
    GpuMeasurement *Context::measurement_gpu() const {
        auto &self = *impl;
        if (!self.host_query_reset || !self.info.timestamp_valid_bits) {
            TracyMessageL("Vulkan Tracy unavailable: timestamp or hostQueryReset unsupported");
            return nullptr;
        }
        const auto epoch = measurement::detail::generation.load();
        if (!self.measurement || self.measurement->generation != epoch) {
            const auto get_device = self.instance_function<PFN_vkGetDeviceProcAddr>("vkGetDeviceProcAddr");
            // Official initialization waits for this queue. Only after it finishes
            // may the previous session's query pool be destroyed.
            auto next = std::make_unique<GpuMeasurement>(*this, self.get_instance, get_device);
            self.measurement = std::move(next);
        }
        return self.measurement.get();
    }
    void Context::collect_measurement() const {
        auto &profile = impl->measurement;
        if (profile && profile->generation == measurement::detail::generation.load() &&
            measurement::detail::recording.load() && tracy::GetProfiler().IsConnected()) {
            TracyVkCollectHost(profile->context);
        }
    }
    void Context::begin_label(VkCommandBuffer commands, const char *name) const {
        if (!impl->api.vkCmdBeginDebugUtilsLabelEXT) {
            return;
        }
        VkDebugUtilsLabelEXT info{VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
        info.pLabelName = name;
        info.color[0] = .15f;
        info.color[1] = .6f;
        info.color[2] = .9f;
        info.color[3] = 1;
        impl->api.vkCmdBeginDebugUtilsLabelEXT(commands, &info);
    }
    void Context::end_label(VkCommandBuffer commands) const {
        if (impl->api.vkCmdEndDebugUtilsLabelEXT) {
            impl->api.vkCmdEndDebugUtilsLabelEXT(commands);
        }
    }
    VkInstance Context::instance() const {
        return impl->instance;
    }
    PFN_vkGetInstanceProcAddr Context::instance_loader() const {
        return impl->get_instance;
    }
    VkPhysicalDevice Context::physical_device() const {
        return impl->physical;
    }
    VkDevice Context::device() const {
        return impl->device;
    }
    VkQueue Context::queue() const {
        return impl->queue;
    }
    std::recursive_mutex &Context::submission_mutex() const {
        return impl->submission_mutex;
    }
    MemoryAllocator &Context::memory_allocator() const {
        return *impl->allocator;
    }
    std::shared_ptr<memory::Budget> Context::cpu_memory() const {
        return impl->cpu_memory;
    }
    MemoryUsage Context::memory_usage() const {
        return impl->allocator->usage();
    }
    std::uint32_t Context::queue_family() const {
        return impl->family;
    }
    const DeviceInfo &Context::info() const {
        return impl->info;
    }
    const DeviceApi &Context::api() const {
        return impl->api;
    }
    VkFormatProperties Context::format_properties(VkFormat format) const {
        VkFormatProperties result{};
        impl->instance_function<PFN_vkGetPhysicalDeviceFormatProperties>("vkGetPhysicalDeviceFormatProperties")(
            impl->physical, format, &result);
        return result;
    }
    VkFormatFeatureFlags2 Context::optimal_format_features(VkFormat format) const {
        VkFormatProperties3 features{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
        VkFormatProperties2 properties{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &features};
        impl->instance_function<PFN_vkGetPhysicalDeviceFormatProperties2>("vkGetPhysicalDeviceFormatProperties2")(
            impl->physical, format, &properties);
        return features.optimalTilingFeatures;
    }
    VkImageFormatProperties Context::image_properties(
        VkFormat format, VkImageUsageFlags usage, VkImageCreateFlags flags, VkImageType type) const {
        VkImageFormatProperties result{};
        check(impl->instance_function<PFN_vkGetPhysicalDeviceImageFormatProperties>(
                  "vkGetPhysicalDeviceImageFormatProperties")(
                  impl->physical, format, type, VK_IMAGE_TILING_OPTIMAL, usage, flags, &result),
            "Query native image format support");
        return result;
    }
    std::shared_ptr<ValidationLog> Context::validation_log() const {
        return impl->log;
    }
    void Context::wait_idle() const {
        QCODEX_MEASURE_WAIT(Vulkan::Device_idle);
        const std::lock_guard lock(impl->submission_mutex);
        check(impl->api.vkDeviceWaitIdle(impl->device), "Wait for native device");
    }
} // namespace qcodex::vulkan
