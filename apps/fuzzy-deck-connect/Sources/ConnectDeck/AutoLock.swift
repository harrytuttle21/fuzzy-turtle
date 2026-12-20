import AppKit

/// Verrouille le coffre après un délai d'inactivité (réglage « autoLockMinutes », 0 = jamais).
@MainActor
final class AutoLock {
    static let shared = AutoLock()
    private var last = Date()
    private var timer: Timer?
    private var started = false

    func start() {
        guard !started else { return }
        started = true
        let mask: NSEvent.EventTypeMask = [.keyDown, .leftMouseDown, .rightMouseDown, .otherMouseDown,
                                           .mouseMoved, .scrollWheel, .leftMouseDragged]
        NSEvent.addLocalMonitorForEvents(matching: mask) { [weak self] e in
            Task { @MainActor in self?.last = Date() }
            return e
        }
        timer = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.tick() }
        }
    }

    private func tick() {
        let minutes = UserDefaults.standard.integer(forKey: "autoLockMinutes")
        let store = Store.shared
        guard minutes > 0, store.state == .unlocked else { last = Date(); return }
        if Date().timeIntervalSince(last) >= Double(minutes) * 60 { store.lock() }
    }
}
