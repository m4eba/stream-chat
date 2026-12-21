#include "process_usage.h"
#include <QDir>
#include <QFile>
#include <QLibrary>
#include <vector>
#ifdef Q_OS_LINUX
#include <sys/resource.h>
#endif
#ifdef Q_OS_WIN
#include <QHash>
#include <QSet>
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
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
#ifdef Q_OS_WIN
        QLibrary library("vulkan-1");
#else
        QLibrary library("vulkan", 1);
#endif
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

#ifdef Q_OS_WIN
namespace {

// Of 100 ns
qint64 ticks(const FILETIME& time)
{
    return (qint64(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

// In milliseconds. Windows doesn't keep the time of finished programs, so without the ones it runs
qint64 cpuTime()
{
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return 0;
    return (ticks(kernel) + ticks(user)) / 10000;
}

struct Process {
    qint64 created = 0;
    qint64 workingSet = 0;
};

Process process(DWORD id)
{
    const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!handle) return {};
    Process result;
    FILETIME created, exited, kernel, user;
    if (GetProcessTimes(handle, &created, &exited, &kernel, &user)) result.created = ticks(created);
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(handle, &counters, sizeof(counters))) result.workingSet = qint64(counters.WorkingSetSize);
    CloseHandle(handle);
    return result;
}

// Together with the programs that it runs
qint64 memory()
{
    QMultiHash<DWORD, DWORD> children;
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        for (bool more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry))
            if (entry.th32ProcessID != entry.th32ParentProcessID)
                children.insert(entry.th32ParentProcessID, entry.th32ProcessID);
        CloseHandle(snapshot);
    }
    qint64 bytes = 0;
    QSet<DWORD> counted;
    QList<std::pair<DWORD, qint64>> processes{{GetCurrentProcessId(), 0}};  // With the parent's start
    while (!processes.isEmpty()) {
        const auto [id, parentCreated] = processes.takeLast();
        const Process found = process(id);
        // Windows keeps the number of a finished parent and gives it to new programs,
        // so one that started before its parent is someone else's
        if (found.created < parentCreated || counted.contains(id)) continue;
        counted.insert(id);
        bytes += found.workingSet;
        for (const DWORD child : children.values(id)) processes.append({child, found.created});
    }
    return bytes;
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
#elif defined(Q_OS_WIN)
    usage["cpu"] = cpuTime();
    usage["memory"] = memory();
#endif
    return usage;
}
