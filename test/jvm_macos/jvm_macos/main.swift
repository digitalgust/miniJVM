import Foundation
import Darwin

private func runtimeDirectory() -> URL? {
    var candidates: [URL] = []

    if let executableURL = Bundle.main.executableURL {
        candidates.append(executableURL.deletingLastPathComponent())
    }
    if let executablePath = CommandLine.arguments.first {
        candidates.append(URL(fileURLWithPath: executablePath).standardizedFileURL.deletingLastPathComponent())
    }
    candidates.append(URL(fileURLWithPath: FileManager.default.currentDirectoryPath))

    return candidates.first { candidate in
        let root = candidate.standardizedFileURL
        return FileManager.default.fileExists(atPath: root.appendingPathComponent("lib/minijvm_rt.jar").path)
            && FileManager.default.fileExists(atPath: root.appendingPathComponent("libex/glfw_gui.jar").path)
    }
}

func execjvm() {
    guard let appDirectory = runtimeDirectory() else {
        fputs("Could not find the JVM runtime resources next to the executable.\n", stderr)
        return
    }

    guard FileManager.default.changeCurrentDirectoryPath(appDirectory.path) else {
        fputs("Could not set the working directory to \(appDirectory.path).\n", stderr)
        return
    }

    guard let appPath = strdup(appDirectory.path) else {
        fputs("Could not convert the runtime directory to a C string.\n", stderr)
        return
    }
    defer { free(appPath) }

    _ = call_jvm(appPath)
}

execjvm()
