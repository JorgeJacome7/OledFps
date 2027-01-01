#include "fps.h"
#include "PresentData/PresentMonTraceConsumer.hpp"
#include "PresentData/PresentMonTraceSession.hpp"
#include <algorithm>
#include <cmath>

static const wchar_t* kSession = L"OledFpsEtwSession";

FpsCounter::FpsCounter() = default;
FpsCounter::~FpsCounter() { Stop(); }

ULONG FpsCounter::Start(int lowWindowSec) {
    if (running_) return 0;
    lowSec_ = lowWindowSec;
    selfPid_ = GetCurrentProcessId();
    hist_.clear();
    consumer_ = std::make_unique<PMTraceConsumer>();
    // Solo lo necesario para saber que fotogramas llegan a la pantalla
    consumer_->mTrackDisplay = true;
    consumer_->mTrackGPU = false;
    consumer_->mTrackInput = false;
    session_ = std::make_unique<PMTraceSession>();
    session_->mPMConsumer = consumer_.get();
    ULONG st = session_->Start(nullptr, kSession);
    if (st == ERROR_ALREADY_EXISTS) {          // sesion huerfana de una ejecucion anterior
        StopNamedTraceSession(kSession);
        st = session_->Start(nullptr, kSession);
    }
    if (st != ERROR_SUCCESS) { session_.reset(); consumer_.reset(); return st; }
    consumer_->mDeferralTimeLimit = session_->mTimestampFrequency.QuadPart * 2;
    TRACEHANDLE th = session_->mTraceHandle;
    thread_ = std::thread([th]() mutable {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        ProcessTrace(&th, 1, nullptr, nullptr);   // bloquea hasta que se cierre la sesion
    });
    running_ = true;
    return 0;
}

void FpsCounter::Stop() {
    if (!running_) return;
    session_->Stop();                 // cierra la sesion ETW; ProcessTrace termina
    if (thread_.joinable()) thread_.join();
    session_.reset();
    consumer_.reset();
    hist_.clear();
    names_.clear();
    running_ = false;
}

std::wstring FpsCounter::ExeName(DWORD pid) {
    auto it = names_.find(pid);
    if (it != names_.end()) return it->second;
    std::wstring name;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (h) {
        wchar_t buf[MAX_PATH]; DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(h, 0, buf, &n)) {
            name.assign(buf, n);
            size_t p = name.find_last_of(L'\\');
            if (p != std::wstring::npos) name = name.substr(p + 1);
        }
        CloseHandle(h);
    }
    if (name.empty()) name = L"?";
    names_[pid] = name;
    return name;
}

FpsSample FpsCounter::Poll() {
    FpsSample out;
    if (!running_) return out;
    const double freq = (double)session_->mTimestampFrequency.QuadPart;

    std::vector<std::shared_ptr<PresentEvent>> evs;
    consumer_->DequeuePresentEvents(evs);
    uint64_t newest = 0;
    for (auto& e : evs) {
        if (e->IsLost || e->PresentFailed || e->FinalState != PresentResult::Presented) continue;
        if (e->ProcessId == selfPid_) continue;
        auto& h = hist_[e->ProcessId];
        for (auto& d : e->Displayed) {        // cada vez que el fotograma se mostro en pantalla
            if (d.second == 0) continue;
            h.t.push_back(d.second);
            newest = std::max<uint64_t>(newest, d.second);
        }
    }
    LARGE_INTEGER nowq; QueryPerformanceCounter(&nowq);
    uint64_t now = (uint64_t)nowq.QuadPart;
    uint64_t keep = (uint64_t)(lowSec_ * freq);
    for (auto it = hist_.begin(); it != hist_.end();) {
        auto& t = it->second.t;
        while (!t.empty() && now - std::min(now, t.front()) > keep) t.pop_front();
        if (t.empty()) it = hist_.erase(it); else ++it;
    }

    // Proceso a mostrar: el de la ventana en primer plano si presenta; si no, el mas activo
    DWORD fg = 0;
    if (HWND w = GetForegroundWindow()) GetWindowThreadProcessId(w, &fg);
    uint64_t recent = (uint64_t)(3.0 * freq);   // ETW entrega por rafagas: tolerar ~3 s de retraso
    auto recentCount = [&](History& h) {
        size_t n = 0;
        for (auto i = h.t.rbegin(); i != h.t.rend() && now - std::min(now, *i) <= recent; ++i) n++;
        return n;
    };
    DWORD best = 0; size_t bestN = 0;
    auto fgIt = hist_.find(fg);
    if (fg && fgIt != hist_.end() && recentCount(fgIt->second) >= 2) { best = fg; }
    else for (auto& kv : hist_) {
        size_t n = recentCount(kv.second);
        if (n > bestN && _wcsicmp(ExeName(kv.first).c_str(), L"dwm.exe") != 0) { best = kv.first; bestN = n; }
    }
    if (!best || hist_[best].t.size() < 2) return out;

    auto& t = hist_[best].t;
    // FPS: fotogramas del ultimo segundo
    uint64_t oneSec = (uint64_t)freq;
    size_t cnt = 0; uint64_t first = 0, last = t.back();
    for (auto i = t.rbegin(); i != t.rend(); ++i) {
        if (last - std::min(last, *i) > oneSec) break;
        first = *i; cnt++;
    }
    if (now - std::min(now, last) > (uint64_t)(3.0 * freq)) return out;   // ya no se presenta
    if (cnt >= 2 && last > first) out.fps = (cnt - 1) * freq / (double)(last - first);

    // 1% low: promedio de los tiempos de fotograma del 1% peor dentro de la ventana
    std::vector<double> ft;
    ft.reserve(t.size());
    for (size_t i = 1; i < t.size(); i++) {
        if (t[i] <= t[i - 1]) continue;
        double ms = (double)(t[i] - t[i - 1]) * 1000.0 / freq;
        if (ms < 2000.0) ft.push_back(ms);    // ignorar pausas largas (cargas, minimizado)
    }
    if (ft.size() >= 20) {
        size_t k = std::max<size_t>(1, ft.size() / 100);
        std::nth_element(ft.begin(), ft.end() - k, ft.end());
        double sum = 0;
        for (size_t i = ft.size() - k; i < ft.size(); i++) sum += ft[i];
        out.low1 = 1000.0 / (sum / k);
    }
    { size_t n = std::min<size_t>(t.size(), 121);
      for (size_t i = t.size() - n + 1; i < t.size(); i++)
        out.frameMs.push_back(t[i] > t[i-1] ? (float)((double)(t[i] - t[i-1]) * 1000.0 / freq) : 0.0f); }
    out.valid = out.fps > 0;
    out.pid = best;
    out.exe = ExeName(best);
    return out;
}
