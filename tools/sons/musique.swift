// musique 1|2|3 sortie.wav : trois propositions pour le menu, en boucle sans couture.
import Foundation
let R = 48000.0, PI2 = 2 * Double.pi
struct Rng { var s: UInt64; init(_ v: Int) { s = UInt64(truncatingIfNeeded: v &* 2654435761 &+ 88172645463325252) | 1; for _ in 0..<4 { _ = next() } }; mutating func next() -> Double { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return Double(s % 1_000_003) / 1_000_003 }; mutating func sig() -> Double { next() * 2 - 1 } }
func hz(_ m: Double) -> Double { 440 * pow(2, (m - 69) / 12) }
typealias St = ([Double], [Double])
func lp(_ x: [Double], _ f: Double) -> [Double] { let g = tan(.pi * f / R), k = 1.35, a1 = 1 / (1 + g * (g + k)); var a = 0.0, b = 0.0; return x.map { let v3 = $0 - b, v1 = a1 * a + g * a1 * v3, v2 = b + g * a1 * a + g * g * a1 * v3; a = 2 * v1 - a; b = 2 * v2 - b; return v2 } }
func hp(_ x: [Double], _ f: Double) -> [Double] { let g = tan(.pi * f / R), k = 1.35, a1 = 1 / (1 + g * (g + k)); var a = 0.0, b = 0.0; return x.map { let v3 = $0 - b, v1 = a1 * a + g * a1 * v3, v2 = b + g * a1 * a + g * g * a1 * v3; a = 2 * v1 - a; b = 2 * v2 - b; return $0 - k * v1 - v2 } }
func bp(_ x: [Double], _ lo: Double, _ hi: Double) -> [Double] { lp(hp(x, lo), hi) }
func noise(_ d: Double, _ seed: Int) -> [Double] { var r = Rng(seed); return (0..<Int(d * R)).map { _ in r.sig() } }
func rel(_ t: Double, _ d: Double, _ k: Double) -> Double { t < d ? 1 : exp(-(t - d) / k) }

// --- instruments, chacun rend (gauche, droite)
func rhodes(_ m: Double, _ d: Double, _ v: Double, _ start: Double) -> St {
  let f = hz(m), n = Int((d + 0.5) * R), tau = 1.9 * pow(261 / f, 0.45); var l = [Double](repeating: 0, count: n), r = l
  for i in 0..<n { let t = Double(i) / R, e = exp(-t / tau) * rel(t, d, 0.11) * min(1, t / 0.004), idx = (0.35 + 0.85 * v) * exp(-t / 0.5) + 0.10, tine = 0.07 * v * exp(-t / 0.05), pan = 0.16 * sin(PI2 * 3.9 * (t + start))
    let a = PI2 * f * 0.9994 * t, b = PI2 * f * 1.0006 * t; let y1 = sin(a + idx * sin(a)) + tine * sin(a * 7), y2 = sin(b + idx * sin(b)) + tine * sin(b * 7); l[i] = y1 * e * v * (1 + pan); r[i] = y2 * e * v * (1 - pan) }
  return (lp(l, 2600), lp(r, 2600)) }
func modal(_ m: Double, _ d: Double, _ v: Double, _ start: Double, _ parts: [(Double, Double, Double)], trem: Double = 0, attack: Double = 0.003, pan: Double = 0, damp: Double = 0.3, top: Double = 6000) -> St {
  let f = hz(m), n = Int((d + 1.2) * R); var x = [Double](repeating: 0, count: n)
  for (k, a, tau) in parts where f * k < 12000 { let w = PI2 * f * k, q = tau * pow(440 / f, 0.35); for i in 0..<n { let t = Double(i) / R; x[i] += sin(w * t) * a * exp(-t / q) } }
  for i in 0..<n { let t = Double(i) / R; x[i] *= v * min(1, t / attack) * rel(t, d, damp) * (1 - trem * (0.5 + 0.5 * sin(PI2 * 4.8 * (t + start)))) }
  let y = lp(x, top); return (y.map { $0 * (1 - pan) }, y.map { $0 * (1 + pan) }) }
func vibes(_ m: Double, _ d: Double, _ v: Double, _ s: Double) -> St { modal(m, d, v, s, [(1, 1, 1.5), (4, 0.16 * v, 0.35), (9.8, 0.03 * v, 0.06)], trem: 0.3, attack: 0.005, pan: 0.15, top: 4200) }
func kalimba(_ m: Double, _ d: Double, _ v: Double, _ s: Double) -> St { modal(m, d, v, s, [(1, 1, 0.55), (2, 0.10, 0.25), (5.4, 0.10 * v, 0.05)], attack: 0.004, pan: 0.2, top: 3600) }
func celesta(_ m: Double, _ d: Double, _ v: Double, _ s: Double) -> St { modal(m, d, v, s, [(1, 1, 1.1), (2, 0.05, 0.6), (4, 0.13 * v, 0.28), (8, 0.02 * v, 0.07)], attack: 0.004, pan: 0.12, top: 4800) }
func piano(_ m: Double, _ d: Double, _ v: Double, _ s: Double, _ pan: Double = -0.15) -> St {
  let f = hz(m), n = Int((d + 0.6) * R); var x = [Double](repeating: 0, count: n), rr = Rng(Int(m * 7))
  for k in 1...9 { let K = Double(k), fk = f * K * sqrt(1 + 0.0004 * K * K); if fk > 5000 { break }; let a = exp(-0.62 * (K - 1)), tau = 1.7 / (1 + 0.45 * K) * pow(261 / f, 0.5), p = rr.next() * 6; for i in 0..<n { let t = Double(i) / R; x[i] += a * exp(-t / tau) * (sin(PI2 * fk * 0.9997 * t + p) + sin(PI2 * fk * 1.0003 * t + p)) * 0.5 } }
  let h = bp(noise(0.05, Int(m)), 120, 500); for i in 0..<n { let t = Double(i) / R; x[i] = (x[i] + (i < h.count ? h[i] * 0.35 * exp(-t / 0.012) : 0)) * v * min(1, t / 0.007) * rel(t, d, 0.16) }
  let y = lp(x, 1500 + 1100 * v); return (y.map { $0 * (1 - pan) }, y.map { $0 * (1 + pan) }) }
func upright(_ m: Double, _ d: Double, _ v: Double, _ seed: Int) -> St {
  let f = hz(m), n = Int((d + 0.25) * R); var x = [Double](repeating: 0, count: n); let amp = [1, 0.62, 0.42, 0.24, 0.15, 0.09, 0.05, 0.03]; var ph = 0.0
  for i in 0..<n { let t = Double(i) / R; ph += PI2 * f * (1 - 0.012 * exp(-t / 0.02)) / R; var y = 0.0; for k in 0..<8 { y += amp[k] * exp(-t * (1.1 + 0.95 * Double(k))) * sin(ph * Double(k + 1)) }; x[i] = y * v * min(1, t / 0.011) * rel(t, d, 0.05) }
  let h = bp(noise(0.03, seed), 250, 900); for i in 0..<h.count { x[i] += h[i] * 0.22 * v * exp(-Double(i) / R / 0.007) }
  let y = lp(x, 1300); return (y, y) }
func round_(_ m: Double, _ d: Double, _ v: Double) -> St { let f = hz(m), n = Int((d + 0.2) * R); let x = (0..<n).map { i -> Double in let t = Double(i) / R, a = PI2 * f * t; return tanh(1.3 * (sin(a) + 0.34 * sin(2 * a) * exp(-t / 0.5) + 0.14 * sin(3 * a) * exp(-t / 0.25))) * v * min(1, t / 0.014) * exp(-t / 1.6) * rel(t, d, 0.06) }; let y = lp(x, 900); return (y, y) }
func strings(_ m: Double, _ d: Double, _ v: Double, _ seed: Int) -> St {
  let f = hz(m), n = Int((d + 1.6) * R); var o = [[Double]](repeating: [Double](repeating: 0, count: n), count: 2), r = Rng(seed + Int(m))
  for c in 0..<2 { for _ in 0..<3 { let det = 1 + 0.0035 * r.sig(), rate = 4.6 + r.next() * 0.9, p0 = r.next() * 6; var phs = (0..<14).map { _ in r.next() * 6 }; let K = min(14, Int(2600 / f)); if K < 1 { continue }
    for i in 0..<n { let t = Double(i) / R, w = PI2 * f * det * (1 + 0.0022 * min(1, t / 1.2) * sin(PI2 * rate * t + p0)) / R; var y = 0.0; for k in 0..<K { phs[k] += w * Double(k + 1); y += sin(phs[k]) / pow(Double(k + 1), 1.35) }; o[c][i] += y } }
    for i in 0..<n { let t = Double(i) / R, a = min(1, t / 0.55); o[c][i] *= v * 0.33 * a * a * (3 - 2 * a) * rel(t, d, 0.45) }; o[c] = lp(o[c], 1700) }
  return (o[0], o[1]) }
func mono(_ x: [Double], _ pan: Double = 0) -> St { (x.map { $0 * (1 - pan) }, x.map { $0 * (1 + pan) }) }
func kick(_ v: Double) -> St { var p = 0.0; return mono(lp((0..<Int(0.3 * R)).map { i in let t = Double(i) / R; p += PI2 * (50 + 62 * exp(-t / 0.022)) / R; return sin(p) * exp(-t / 0.1) * v * min(1, t / 0.003) }, 700)) }
func rim(_ v: Double, _ s: Int) -> St { let a = bp(noise(0.12, s), 700, 3200); return mono((0..<a.count).map { i in let t = Double(i) / R; return (0.5 * a[i] * exp(-t / 0.03) + 0.35 * sin(PI2 * 410 * t) * exp(-t / 0.018) + 0.18 * sin(PI2 * 1130 * t) * exp(-t / 0.01)) * v * min(1, t / 0.0015) }, 0.08) }
func shaker(_ v: Double, _ s: Int) -> St { let a = bp(noise(0.1, s), 5200, 9500); return mono((0..<a.count).map { i in let t = Double(i) / R; return a[i] * v * min(1, t / 0.014) * exp(-max(0, t - 0.014) / 0.022) }, 0.25) }
func brush(_ v: Double, _ s: Int) -> St { let a = bp(noise(0.25, s), 900, 5200); return mono((0..<a.count).map { i in let t = Double(i) / R; return (a[i] * exp(-t / 0.055) + 0.25 * sin(PI2 * 185 * t) * exp(-t / 0.035)) * v * min(1, t / 0.004) }, -0.1) }
func swish(_ d: Double, _ v: Double, _ s: Int) -> St { let a = bp(noise(d, s), 1800, 5000); return mono((0..<a.count).map { i in a[i] * v * pow(sin(.pi * Double(i) / Double(a.count)), 1.6) }, -0.2) }
func ride(_ v: Double, _ s: Int) -> St { let a = hp(noise(0.7, s), 6000); let f = [2870.0, 3730, 4910, 5620, 6890, 8130]; return mono((0..<a.count).map { i in let t = Double(i) / R; return (f.reduce(0) { $0 + sin(PI2 * $1 * t) } * 0.05 * exp(-t / 0.22) + 0.10 * a[i] * exp(-t / 0.09)) * v * min(1, t / 0.002) }, 0.3) }

final class Song {
  let bpm: Double, beats: Double, sig: Double, n: Int; var l: [Double], r: [Double], sl: [Double], sr: [Double], count = 0, power = [Int: Double]()
  init(_ b: Double, _ bars: Double, _ s: Double) { bpm = b; sig = s; beats = bars * s; n = Int(beats * 60 / b * R); l = [Double](repeating: 0, count: n); r = l; sl = l; sr = l }
  var beat: Double { 60 / bpm }
  // mesure et temps comptés à partir de 1 ; loose : flottement en secondes ; wet : envoi vers la pièce.
  func put(_ bar: Double, _ b: Double, _ g: Double, _ wet: Double, loose: Double = 0.007, late: Double = 0, row: Int = #line, _ s: (Double) -> St) { count += 1; var q = Rng(count &* 7919); let at = ((bar - 1) * sig + b - 1) * beat + late + loose * q.sig(), x = s(at), v = g * (1 + 0.08 * q.sig()), o = Int(at * R); power[row, default: 0] += hp(x.0, 180).reduce(0) { $0 + $1 * $1 } * v * v; for i in 0..<x.0.count { let j = ((o + i) % n + n) % n; l[j] += x.0[i] * v; r[j] += x.1[i] * v; sl[j] += x.0[i] * v * wet; sr[j] += x.1[i] * v * wet } }
  // Pièce : huit retards croisés, amortis ; deux tours, on garde le second pour que la boucle n'ait pas de couture.
  func finish(_ path: String, room: Double, damp: Double, top: Double, wow: Double = 0, target: Double = -21) {
    let D = [1549, 1867, 2113, 2389, 2657, 2917, 3251, 3559]; var buf = D.map { [Double](repeating: 0, count: $0) }, low = [Double](repeating: 0, count: 8), wl = l, wr = r; let g = D.map { pow(10, -3 * Double($0) / R / room) }
    for pass in 0..<2 { for i in 0..<n { let p = pass * n + i; var o = [0.0, 0, 0, 0, 0, 0, 0, 0], sum = 0.0; for k in 0..<8 { let v = buf[k][p % D[k]]; low[k] = low[k] * damp + v * (1 - damp); o[k] = low[k] * g[k]; sum += o[k] }; sum *= 0.25
        for k in 0..<8 { buf[k][p % D[k]] = (k % 2 == 0 ? sl[i] : sr[i]) * 0.5 + o[k] - sum }
        if pass == 1 { wl[i] = l[i] + 0.8 * (o[0] - o[2] + o[4] - o[6]); wr[i] = r[i] + 0.8 * (o[1] - o[3] + o[5] - o[7]) } } }
    if wow > 0 { let a = wl, b = wr, c1 = Double(max(1, Int(Double(n) / R * 0.45))), c2 = Double(max(1, Int(Double(n) / R * 5.1))); for i in 0..<n { let u = Double(i) / Double(n), d = 40 + wow * R * (sin(PI2 * c1 * u) + 0.12 * sin(PI2 * c2 * u)) + wow * R * 1.2, q = Double(i) - d + Double(n), j = Int(q), t = q - Double(j); wl[i] = a[j % n] * (1 - t) + a[(j + 1) % n] * t; wr[i] = b[j % n] * (1 - t) + b[(j + 1) % n] * t } }
    func loopLP(_ x: [Double]) -> [Double] { let k = min(n, 24000); return Array(hp(lp(Array(x[(n - k)...]) + x, top), 38)[k...]) }
    wl = loopLP(wl); wr = loopLP(wr)
    let e = sqrt((wl.reduce(0) { $0 + $1 * $1 } + wr.reduce(0) { $0 + $1 * $1 }) / Double(2 * n)), k = pow(10, target / 20) / e; var peak = 0.0, d = Data(), out = [Int16](repeating: 0, count: 2 * n)
    for i in 0..<n { let a = tanh(wl[i] * k * 1.05) / 1.05, b = tanh(wr[i] * k * 1.05) / 1.05; peak = max(peak, abs(a), abs(b)); out[2 * i] = Int16(32767 * max(-1, min(1, a))); out[2 * i + 1] = Int16(32767 * max(-1, min(1, b))) }
    func u32(_ v: Int) { withUnsafeBytes(of: UInt32(v).littleEndian) { d.append(contentsOf: $0) } }; func u16(_ v: Int) { withUnsafeBytes(of: UInt16(v).littleEndian) { d.append(contentsOf: $0) } }
    d.append(contentsOf: Array("RIFF".utf8)); u32(36 + 4 * n); d.append(contentsOf: Array("WAVEfmt ".utf8)); u32(16); u16(1); u16(2); u32(48000); u32(192000); u16(4); u16(16); d.append(contentsOf: Array("data".utf8)); u32(4 * n); out.withUnsafeBytes { d.append(contentsOf: $0) }
    try! d.write(to: URL(fileURLWithPath: path)); let big = power.values.max()!; print(power.sorted { $0.key < $1.key }.map { "l\($0.key) \(Int((10 * log10($0.value / big)).rounded()))" }.joined(separator: "  ")); print(path, String(format: "%.1f s, crête %.2f, saut à la boucle %d", Double(n) / R, peak, abs(Int(out[0]) - Int(out[2 * n - 2])))) } }
// "temps note durée force|..." par mesure
func line(_ s: String) -> [(Double, Double, Double, Double)] { s.split(separator: "|").map { let q = $0.split(separator: " ").map { Double($0)! }; return (q[0], q[1], q[2], q.count > 3 ? q[3] : 0.8) } }

func sieste(_ out: String) { // 1 : lo-fi doux, piano électrique, 74 à la noire
  let s = Song(74, 16, 4)
  let ch: [[Double]] = [[57, 60, 64, 67], [55, 59, 62, 67], [53, 57, 60, 64], [53, 57, 59, 64], [52, 55, 59, 62], [55, 59, 60, 64], [53, 57, 60, 64], [53, 57, 60, 62], [57, 60, 64, 67], [56, 60, 62, 67], [55, 59, 62, 67], [55, 58, 61, 64], [53, 57, 60, 64], [53, 57, 59, 64], [52, 55, 59, 62], [58, 60, 62, 67]]
  let bs: [Double] = [41, 40, 38, 43, 48, 45, 38, 43, 41, 41, 40, 45, 38, 43, 48, 48]
  let mel = ["2.5 76 .5 .7|3 74 .5 .65|3.5 72 1.4 .7", "1 71 2.2 .7", "2.5 77 .5 .7|3 76 .5 .65|3.5 72 1.4 .7", "1 74 2.4 .7", "2.5 76 .5 .65|3 79 .5 .7|3.5 83 1.4 .75", "1 81 1.8 .7|3 79 .5 .6|3.5 76 1.2 .65", "1 77 1 .7|2 76 .5 .6|2.5 74 .9 .65|3.5 72 1.3 .6", "1 69 1.4 .6|2.5 72 .9 .6|3.5 74 1.4 .65", "1 76 2.5 .7", "1 74 1.4 .65|2.5 72 .5 .6|3 72 1.8 .6", "1.5 71 .5 .6|2 74 .9 .65|3 79 1.8 .7", "1 76 1.4 .7|2.5 73 .9 .6|3.5 70 1.3 .6", "1 69 1.4 .6|2.5 72 .5 .6|3 76 .5 .65|3.5 77 1.4 .7", "1 76 1.8 .7|3 74 1.8 .6", "1 72 .9 .65|2 71 .9 .55|3 67 1.8 .6", "3 69 .5 .55|3.5 72 .5 .6|4 74 .9 .6"]
  for b in 0..<16 { let B = Double(b + 1)
    for (i, m) in ch[b].enumerated() { s.put(B, 1, 0.24, 0.35, loose: 0.004, late: Double(i) * 0.012) { rhodes(m, 1.9 * s.beat, 0.62, $0) }; s.put(B, b % 2 == 0 ? 3.5 : 2.75, 0.17, 0.35, loose: 0.004, late: Double(i) * 0.009) { rhodes(m, 1.1 * s.beat, 0.45, $0) } }
    s.put(B, 1, 0.52, 0.02) { _ in round_(bs[b], 1.6 * s.beat, 0.9) }; s.put(B, 3, 0.38, 0.02) { _ in round_(bs[b] + (b % 4 == 3 ? 7 : 0), 0.7 * s.beat, 0.8) }; if b % 2 == 1 { s.put(B, 4.5, 0.3, 0.02) { _ in round_(bs[(b + 1) % 16] - 1, 0.4 * s.beat, 0.7) } }
    for (t, m, d, v) in line(mel[b]) { s.put(B, t, 0.36, 0.6, loose: 0.01, late: 0.018) { kalimba(m, d * s.beat, v, $0) } }
    s.put(B, 1, 0.42, 0.03) { _ in kick(0.9) }; s.put(B, b % 2 == 0 ? 3.5 : 2.75, 0.28, 0.03) { _ in kick(0.8) }
    s.put(B, 2, 0.34, 0.25, late: 0.012) { _ in rim(0.9, b) }; s.put(B, 4, 0.34, 0.25, late: 0.012) { _ in rim(1, b + 40) }
    for i in 0..<8 { s.put(B, 1 + Double(i) * 0.5 + (i % 2 == 1 ? 0.06 : 0), i % 2 == 1 ? 0.22 : 0.12, 0.1) { _ in shaker(0.9, b * 8 + i) } } }
  s.finish(out, room: 1.5, damp: 0.5, top: 6500, wow: 0.0009) }

func gouttiere(_ out: String) { // 2 : jazz feutré, contrebasse et vibraphone, 92 à la noire
  let s = Song(92, 16, 4), S = 2.0 / 3
  let ch: [[Double]] = [[53, 57, 60, 64], [53, 57, 60, 64], [53, 57, 58, 62], [55, 58, 61, 65], [53, 57, 60, 64], [57, 60, 62, 65], [55, 58, 62, 64], [53, 57, 60, 64], [53, 57, 58, 62], [52, 57, 58, 62], [52, 55, 57, 60], [57, 60, 62, 65], [55, 58, 62, 64], [55, 58, 61, 65], [53, 57, 60, 64], [55, 58, 61, 65]]
  let walk: [[Double]] = [[38, 41, 45, 48], [50, 48, 45, 44], [43, 46, 50, 46], [45, 43, 40, 39], [38, 41, 45, 48], [46, 50, 53, 50], [40, 43, 46, 45], [38, 45, 41, 42], [43, 46, 50, 49], [48, 46, 43, 40], [41, 45, 48, 45], [46, 45, 43, 41], [40, 43, 46, 50], [45, 49, 52, 46], [50, 45, 41, 38], [45, 43, 40, 39]]
  let mel = ["1.67 69 .3 .6|2 74 .6 .65|2.67 77 .3 .6|3 76 .6 .7|3.67 74 .3 .55", "1 69 2.4 .65", "1.67 70 .3 .6|2 74 .6 .65|2.67 79 .3 .65|3 77 .6 .7|3.67 74 .3 .55", "1 73 1.6 .65|2.67 70 1 .6", "1.67 69 .3 .6|2 74 .6 .65|2.67 77 .3 .65|3 81 1.6 .75", "1 79 .9 .65|2 77 .6 .6|2.67 74 1.4 .6", "1 76 .6 .65|1.67 74 .3 .55|2 70 .9 .6|3 74 .6 .6|3.67 76 .3 .6", "1 74 2.6 .65", "1 82 1.6 .7|2.67 81 .3 .6|3 79 .6 .65|3.67 77 .3 .55", "1 76 1.6 .65|2.67 74 1.3 .55", "1 81 1.6 .7|2.67 79 .3 .6|3 77 .6 .6|3.67 76 .3 .55", "1 74 1.9 .6|3 77 1.6 .6", "1 79 .6 .65|1.67 77 .3 .55|2 76 .6 .6|2.67 74 .3 .55|3 70 1.6 .6", "1 69 .6 .55|1.67 70 .3 .55|2 73 2.4 .6", "1 77 .9 .65|2 76 .6 .6|2.67 74 2 .65", ""]
  for b in 0..<16 { let B = Double(b + 1)
    for (i, m) in walk[b].enumerated() { s.put(B, Double(i + 1), 0.40, 0.06, loose: 0.006) { _ in upright(m, 0.86 * s.beat, i % 2 == 0 ? 0.95 : 0.82, b * 4 + i) } }
    let hits: [(Double, Double, Double)] = b % 2 == 0 ? [(1, 0.5, 0.5), (2 + S, 0.9, 0.45)] : [(1 + S, 0.5, 0.42), (3, 1.4, 0.48)]
    for (t, d, v) in hits { for (i, m) in ch[b].enumerated() { s.put(B, t, 0.23, 0.3, loose: 0.004, late: Double(i) * 0.005) { rhodes(m, d * s.beat, v, $0) } } }
    for (t, m, d, v) in line(mel[b]) { s.put(B, t, 0.38, 0.5, loose: 0.012, late: 0.02) { vibes(m, d * s.beat + 0.25, v, $0) } }
    for t in [2.0, 4.0] { s.put(B, t, 0.26, 0.15) { _ in brush(0.9, b * 2 + Int(t)) } }
    for t in [1.0, 3.0] { s.put(B, t, 0.12, 0.1) { _ in swish(1.5 * s.beat, 0.9, b * 3 + Int(t)) } }
    for t in [1, 2, 2 + S, 3, 4, 4 + S] { s.put(B, t, t == 2 || t == 4 ? 0.26 : 0.18, 0.15, loose: 0.004) { _ in ride(0.8, b * 9 + Int(t * 3)) } } }
  s.finish(out, room: 1.1, damp: 0.45, top: 7500) }

func valse(_ out: String) { // 3 : valse rêveuse, célesta, piano étouffé et cordes, 88 à la noire
  let s = Song(88, 24, 3)
  let A: [(Double, [Double])] = [(43, [59, 62, 66]), (47, [57, 62, 66]), (48, [59, 64, 67]), (48, [57, 63, 67]), (47, [59, 62, 67]), (40, [59, 62, 66]), (45, [60, 64, 67]), (50, [60, 64, 67])]
  let Bp: [(Double, [Double])] = [(43, [59, 62, 66]), (47, [57, 63, 66]), (40, [59, 62, 67]), (38, [59, 62, 67]), (48, [59, 64, 67]), (48, [57, 63, 67]), (43, [59, 62, 64]), (50, [60, 64, 67])]
  let ch = A + Bp + A
  let mel = ["1 71 .9 .7|2 74 .9 .65|3 78 .9 .7", "1 81 1.9 .75|3 78 .9 .6", "1 79 .9 .7|2 76 .9 .6|3 74 .9 .6", "1 75 1.9 .7|3 74 .9 .55", "1 71 .9 .65|2 74 .9 .65|3 79 .9 .7", "1 78 1.9 .7|3 76 .9 .6", "1 72 .9 .65|2 76 .9 .65|3 81 .9 .7", "1 79 1.9 .7|3 81 .9 .65",
    "1 83 1.9 .75|3 81 .9 .65", "1 78 .9 .7|2 75 .9 .6|3 71 .9 .6", "1 79 1.9 .7|3 78 .9 .6", "1 76 .9 .65|2 79 .9 .65|3 83 .9 .7", "1 76 .9 .7|2 74 .9 .6|3 72 .9 .6", "1 75 .9 .7|2 72 .9 .6|3 69 .9 .6", "1 71 2.6 .7", "2 74 .9 .6|3 76 .9 .6",
    "1 71 .9 .7|2 74 .9 .65|3 78 .9 .7", "1 81 1.9 .75|3 78 .9 .6", "1 79 .9 .7|2 76 .9 .6|3 74 .9 .6", "1 75 1.9 .7|3 74 .9 .55", "1 74 .9 .65|2 79 .9 .65|3 83 .9 .7", "1 81 1.9 .7|3 79 .9 .6", "1 76 .9 .65|2 72 .9 .6|3 69 .9 .55", "1 74 2.6 .6"]
  for b in 0..<24 { let B = Double(b + 1), (root, v) = ch[b]
    s.put(B, 1, 0.5, 0.15) { piano(root, 2.6 * s.beat, 0.55, $0, 0) }; s.put(B, 1, 0.34, 0.03) { _ in upright(root, 1.7 * s.beat, 0.8, b) }
    for t in [2.0, 3.0] { for (i, m) in v.enumerated() { s.put(B, t, t == 2 ? 0.20 : 0.16, 0.3, loose: 0.006, late: Double(i) * 0.008) { piano(m, 0.75 * s.beat, 0.42, $0) } } }
    for (i, m) in ([v[0] - 12] + v).enumerated() where b % 2 == 0 || ch[b - 1].1 != v { s.put(B, 1, 0.075, 0.5, loose: 0.02) { _ in strings(m + (i == 0 ? 12 : 0), 2.9 * s.beat, 0.8, b * 5 + i) } }
    for (t, m, d, vel) in line(mel[b]) { s.put(B, t, 0.36, 0.75, loose: 0.01, late: 0.01) { celesta(m, d * s.beat + 0.3, vel, $0) } } }
  s.finish(out, room: 2.1, damp: 0.4, top: 8000) }
let w = CommandLine.arguments[1], o = CommandLine.arguments[2]
if w == "1" { sieste(o) } else if w == "2" { gouttiere(o) } else { valse(o) }
