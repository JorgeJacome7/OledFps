// OledFps: PresentData usa el marco de logging de PresentMon (que necesita cereal/vcpkg).
// Aqui se define una version minima y sin salida: los mensajes de log se descartan.
// Solo se implementan las funciones que PresentData enlaza.
#include <IntelPresentMon/CommonUtilities/log/EntryBuilder.h>
#include <IntelPresentMon/CommonUtilities/log/Log.h>
#include <IntelPresentMon/CommonUtilities/log/IChannel.h>

namespace pmon::util::log {
    std::shared_ptr<IChannel> GetDefaultChannel() noexcept { return {}; }

    EntryBuilder::EntryBuilder(Level, const char*, const char*, int) noexcept {}
    EntryBuilder::EntryBuilder(Level, std::string, std::string, int) noexcept {}
    EntryBuilder::~EntryBuilder() {}
    EntryBuilder& EntryBuilder::note(std::string) noexcept { return *this; }
    EntryBuilder& EntryBuilder::to(std::shared_ptr<IEntrySink>) noexcept { return *this; }
    EntryBuilder& EntryBuilder::subsys(Subsystem) noexcept { return *this; }
    EntryBuilder& EntryBuilder::first(int) noexcept { return *this; }
    EntryBuilder& EntryBuilder::hr() noexcept { return *this; }
    EntryBuilder& EntryBuilder::hr(uint32_t) noexcept { return *this; }
}
