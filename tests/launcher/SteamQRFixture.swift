extension QRMatrix {
    /// A code-shaped pattern for the review harness: three finder squares and fixed noise. It scans to nothing.
    static let preview: QRMatrix = {
        let n = 29
        var seed: UInt32 = 2630
        var rows: [String] = []
        for r in 0..<n {
            var line = ""
            for c in 0..<n {
                seed = (seed &* 1_103_515_245 &+ 12345) & 0x7fff_ffff
                var dark = (seed >> 16) & 1 == 1
                for (or, oc) in [(0, 0), (0, n - 7), (n - 7, 0)] {
                    let a = r - or, b = c - oc
                    if a >= -1, a <= 7, b >= -1, b <= 7 {
                        dark = a >= 0 && a < 7 && b >= 0 && b < 7 && (a == 0 || a == 6 || b == 0 || b == 6 || (2...4).contains(a) && (2...4).contains(b))
                    }
                }
                line += dark ? "██" : "  "
            }
            rows.append(line)
        }
        return QRMatrix(lines: rows)!
    }()
}
