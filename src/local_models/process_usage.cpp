#include "process_usage.h"
#include <QDir>
#include <QFile>
#include <QLibrary>
#include <vector>
#ifdef Q_OS_LINUX
#include <sys/resource.h>
#endif

#ifdef HAVE_VULKAN
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

// ggml only tells how much all programs use together. Vulkan isn't linked,
// because the server also has to run without it
struct ProcessUsage::Gpu {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice device = VK_NULL_HANDLE;
    PFN_vkDestroyInstance destroyInstance = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties2 memoryProperties = nullptr;

    explicit Gpu(const QString& name)
    {
        QLibrary library("vulkan", 1);
        const auto find = reinterpret_cast<PFN_vkGetInstanceProcAddr>(library.resolve("vkGetInstanceProcAddr"));
        if (!find) return;
        const auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(find(nullptr, "vkCreateInstance"));
        VkApplicationInfo app{};
        app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        info.pApplicationInfo = &app;
        if (!createInstance || createInstance(&info, nullptr, &instance) != VK_SUCCESS) return;

        destroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(find(instance, "vkDestroyInstance"));
        memoryProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(
            find(instance, "vkGetPhysicalDeviceMemoryProperties2"));
        const auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
            find(instance, "vkEnumeratePhysicalDevices"));
        const auto propertiesOf = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
            find(instance, "vkGetPhysicalDeviceProperties"));
        const auto extensionsOf = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
            find(instance, "vkEnumerateDeviceExtensionProperties"));

        uint32_t count = 0;
        enumerate(instance, &count, nullptr);
        std::vector<VkPhysicalDevice> devices(count);
        enumerate(instance, &count, devices.data());
        for (const VkPhysicalDevice candidate : devices) {
            VkPhysicalDeviceProperties properties;
            propertiesOf(candidate, &properties);
            if (name != QString::fromUtf8(properties.deviceName)) continue;
            uint32_t extensionCount = 0;
            extensionsOf(candidate, nullptr, &extensionCount, nullptr);
            std::vector<VkExtensionProperties> extensions(extensionCount);
            extensionsOf(candidate, nullptr, &extensionCount, extensions.data());
            for (const auto& extension : extensions)
                if (qstrcmp(extension.extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME) == 0) device = candidate;
            break;
        }
    }

    ~Gpu()
    {
        if (instance) destroyInstance(instance, nullptr);
    }

    qint64 used() const
    {
        if (!device) return 0;
        VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{};
        budget.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT;
        VkPhysicalDeviceMemoryProperties2 properties{};
        properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2;
        properties.pNext = &budget;
        memoryProperties(device, &properties);
        qint64 bytes = 0;
        for (uint32_t i = 0; i < properties.memoryProperties.memoryHeapCount; ++i)
            if (properties.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
                bytes += qint64(budget.heapUsage[i]);
        return bytes;
    }
};
#else
struct ProcessUsage::Gpu {
    explicit Gpu(const QString&) {}
    qint64 used() const { return 0; }
};
#endif

#ifdef Q_OS_LINUX
namespace {

// In milliseconds. Of children only after they finished
qint64 cpuTime(int who)
{
    rusage usage{};
    getrusage(who, &usage);
    return (usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) * 1000LL
        + (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1000;
}

// Together with the programs that it runs
void addMemory(const QString& process, qint64& memory, qint64& fileMemory)
{
    const QString directory = "/proc/" + process;
    QFile status(directory + "/status");
    if (!status.open(QIODevice::ReadOnly)) return;
    // Lines like "VmRSS:	  269704 kB"
    const QList<QByteArray> lines = status.readAll().split('\n');
    for (const QByteArray& line : lines) {
        const auto bytes = [&line] { return line.simplified().split(' ').value(1).toLongLong() * 1024; };
        if (line.startsWith("VmRSS:")) memory += bytes();
        if (line.startsWith("RssFile:")) fileMemory += bytes();
    }
    const QStringList threads = QDir(directory + "/task").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& thread : threads) {
        QFile file(directory + "/task/" + thread + "/children");
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QStringList children = QString::fromLatin1(file.readAll()).split(' ', Qt::SkipEmptyParts);
        for (const QString& child : children) addMemory(child, memory, fileMemory);
    }
}

}  // namespace
#endif

ProcessUsage::ProcessUsage(const QString& device)
    : m_gpu(device.isEmpty() ? nullptr : std::make_unique<Gpu>(device))
{
}

ProcessUsage::~ProcessUsage() = default;

QJsonObject ProcessUsage::measure() const
{
    QJsonObject usage;
    if (const qint64 bytes = m_gpu ? m_gpu->used() : 0) usage["gpuMemory"] = bytes;
#ifdef Q_OS_LINUX
    usage["cpu"] = cpuTime(RUSAGE_SELF) + cpuTime(RUSAGE_CHILDREN);
    qint64 memory = 0, fileMemory = 0;
    addMemory("self", memory, fileMemory);
    usage["memory"] = memory;
    usage["fileMemory"] = fileMemory;
#endif
    return usage;
}
