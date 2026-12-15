// Run from c5-feeder-pod with swift art/reef.swift on macOS.
import Foundation
import CoreGraphics
import CoreText

let ink = 0x103853, blue = 0x145674, snow = 0xfffbe8, white = 0xffffff
let sun = 0xffac36, peach = 0xff725c, mint = 0x9cf4e2, lagoon = 0x38cde0
let space = CGColorSpaceCreateDeviceRGB()
var g: CGContext!
var bytes = Data()
var header = "#pragma once\n\n// Byte offsets in reef.bin, exported by art/reef.swift.\nenum {\n"

func color(_ hex: Int, _ a: CGFloat = 1) -> CGColor {
    CGColor(red: CGFloat(hex >> 16) / 255, green: CGFloat(hex >> 8 & 255) / 255,
            blue: CGFloat(hex & 255) / 255, alpha: a)
}
func normal(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat) -> CGRect {
    CGRect(x: x, y: y, width: w, height: h)
}
func saved(_ draw: () -> Void) {
    g.saveGState()
    draw()
    g.restoreGState()
}
func fade(_ a: CGFloat, _ draw: () -> Void) {
    saved { g.setAlpha(a); draw() }
}
func at(_ x: CGFloat, _ y: CGFloat, _ scale: CGFloat = 1, _ angle: CGFloat = 0, _ draw: () -> Void) {
    saved { g.translateBy(x: x,y: y); g.rotate(by: angle); g.scaleBy(x: scale,y: scale); draw() }
}
func mirror(_ x: CGFloat, _ draw: () -> Void) {
    draw()
    saved { g.translateBy(x: 2*x,y: 0); g.scaleBy(x: -1,y: 1); draw() }
}
func shape(_ s: String) -> CGPath {
    let p = CGMutablePath()
    let tokens = s.split(separator: " ")
    var i = 0
    func point() -> CGPoint {
        defer {i += 2}
        return CGPoint(x: Double(tokens[i])!, y: Double(tokens[i+1])!)
    }
    while i < tokens.count {
        let op = tokens[i]
        i += 1
        switch op {
        case "M": p.move(to: point())
        case "L": p.addLine(to: point())
        case "Q":
            let a=point(), b=point()
            p.addQuadCurve(to: b, control: a)
        case "C":
            let a=point(), b=point(), d=point()
            p.addCurve(to: d, control1: a, control2: b)
        case "Z": p.closeSubpath()
        default: fatalError("Invalid path: \(op)")
        }
    }
    return p
}
func paint(_ p: CGPath, _ fill: Int, _ border: Int, _ w: CGFloat) {
    if fill != 0 {g.addPath(p); g.setFillColor(color(fill)); g.fillPath()}
    if border != 0 {g.addPath(p); g.setStrokeColor(color(border)); g.setLineWidth(w); g.strokePath()}
}
func path(_ s: String, _ fill: Int, _ border: Int = 0, _ w: CGFloat = 2.5) {
    paint(shape(s),fill,border,w)
}
func stroke(_ s: String, _ c: Int, _ w: CGFloat) { path(s,0,c,w) }
func oval(_ x: CGFloat, _ y: CGFloat, _ rx: CGFloat, _ ry: CGFloat, _ fill: Int, _ border: Int = 0, _ w: CGFloat = 2.5) {
    paint(CGPath(ellipseIn: normal(x-rx,y-ry,rx*2,ry*2),transform: nil), fill,border,w)
}
func dot(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat, _ fill: Int, _ border: Int = 0, _ w: CGFloat = 2.5) {
    oval(x,y,r,r,fill,border,w)
}
func box(_ x: CGFloat,_ y: CGFloat,_ w: CGFloat,_ h: CGFloat,_ r: CGFloat,_ fill: Int,_ border: Int = 0,_ width: CGFloat = 2.5) {
    paint(CGPath(roundedRect: normal(x,y,w,h), cornerWidth: r,cornerHeight: r,transform: nil),fill,border,width)
}
func gradient(_ top: CGFloat, _ bottom: CGFloat, _ colors: [Int]) {
    let grad = CGGradient(colorsSpace: space, colors: colors.map {color($0)} as CFArray, locations: nil)!
    g.drawLinearGradient(grad,start: CGPoint(x: 0,y: top),end: CGPoint(x: 0,y: bottom),
                         options: [.drawsBeforeStartLocation,.drawsAfterEndLocation])
}
func inside(_ s: String,_ draw: () -> Void) {
    saved {g.addPath(shape(s));g.clip(); draw()}
}
func text(_ word: String, _ x: CGFloat, _ y: CGFloat, _ size: CGFloat, _ tint: Int) {
    let attrs: [NSAttributedString.Key:Any] = [
        .init(kCTFontAttributeName as String): CTFontCreateWithName("ArialRoundedMTBold" as CFString,size,nil),
        .init(kCTForegroundColorAttributeName as String): color(tint)]
    let line = CTLineCreateWithAttributedString(NSAttributedString(string: word,attributes: attrs))
    let width = CTLineGetTypographicBounds(line,nil,nil,nil)
    saved {
        g.translateBy(x: round(x-CGFloat(width)/2), y: y)
        g.scaleBy(x: 1,y: -1)
        g.textMatrix = .identity
        g.textPosition = .zero
        CTLineDraw(line,g)
    }
}

// Each sprite row ends at 255. The high bit of a span length marks pixels with alpha.
func sprite(_ key: String,_ w: Int,_ h: Int, _ draw: () -> Void) {
    g = CGContext(data: nil,width: w,height: h,bitsPerComponent: 8,bytesPerRow: w*4,space: space,
                  bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    g.translateBy(x: 0,y: CGFloat(h))
    g.scaleBy(x: 1,y: -1)
    g.setLineJoin(.round)
    g.setLineCap(.round)
    draw()
    let data = g.data!.assumingMemoryBound(to: UInt8.self)
    header += "    ART_\(key)=\(bytes.count),\n"
    let bg = key == "SEA"
    if !bg {bytes.append(UInt8(w)); bytes.append(UInt8(h))}
    for y in 0..<h {
        let src = data.advanced(by: 4*y*w)
        var end = 0
        for x in 0..<w {
            let p = src.advanced(by: x*4)
            if p[3] == 0 {precondition(!bg);continue}
            if !bg && x >= end {
                let blend = p[3] != 255
                end = x+1
                while end < min(w,x+127) && src[end*4+3] != 0 && (src[end*4+3] != 255) == blend {end += 1}
                bytes.append(UInt8(x));bytes.append(UInt8(end-x) | (blend ? 128 : 0))
            }
            let a = max(Int(p[3]),1)
            let r = min(255,Int(p[0])*255/a), green = min(255,Int(p[1])*255/a), b = min(255,Int(p[2])*255/a)
            let v = ((r>>3)<<11) | ((green>>2)<<5) | (b>>3)
            bytes.append(UInt8(v>>8)); bytes.append(UInt8(v&255))
            if !bg && p[3] != 255 {bytes.append(p[3])}
        }
        if !bg {bytes.append(255)}
    }
}

func gleam(_ x: CGFloat,_ y: CGFloat,_ size: CGFloat, _ c: Int = white) {
    at(x,y,size/10) {path("M 0 -10 Q 1 -1 8 0 Q 1 1 0 10 Q -1 1 -8 0 Q -1 -1 0 -10 Z",c)}
}
func bubble(_ x: CGFloat,_ y: CGFloat,_ radius: CGFloat) {
    at(x,y,radius/10) {
        fade(0.3) {dot(0,0,9.4,0xc1ffff)}
        dot(0,0,9,0,0xd0ffff,1.3)
        stroke("M -6 -2 Q -5 -5 -2 -6",white,2.4)
        stroke("M 2 6 Q 6 5 6 1",0x83edff,2)
        dot(4,-4,1.2,white)
    }
}
func shoal(_ x: CGFloat,_ y: CGFloat,_ size: CGFloat,_ c: Int) {
    at(x,y,size/10) {
        path("M -4 0 Q 2 -7 10 0 Q 2 7 -4 0 L -9 4 L -9 -4 Z",c)
    }
}
func kelp(_ x: CGFloat,_ y: CGFloat,_ s: CGFloat,_ base: Int,_ light: Int) {
    at(x,y,s) {
        path("M 0 0 C -4 -15 -36 -25 -29 -39 C -23 -49 -11 -31 -6 -27 C -17 -52 -14 -75 -4 -69 C 6 -63 -5 -43 3 -31 C 10 -54 24 -48 19 -35 C 12 -24 8 -16 10 0 Z",base)
        stroke("M 4 -3 Q -4 -23 -6 -56 M -2 -17 L -19 -32 M 4 -19 L 13 -35",light,2.6)
    }
}
func coral(_ x: CGFloat,_ y: CGFloat,_ s: CGFloat) {
    at(x,y,s) {
        let branch = "M 0 0 Q 4 -22 1 -38 M 2 -13 Q -14 -15 -14 -29 M 1 -23 Q 14 -21 16 -33 M -13 -22 L -21 -24"
        stroke(branch,0xd74c61,10); stroke(branch,0xff8b6c,7.5)
        stroke("M 0 -37 L 0 -32 M -15 -29 L -15 -26 M 15 -33 L 14 -30",0xffd39e,3)
    }
}
sprite("SEA",240,296) {
    gradient(0,204,[0xc6faed,mint,lagoon,0x139fc9,0x186aab])
    fade(0.20) {
        path("M 52 0 L 95 0 L 3 177 L 0 174 L 0 73 Z M 106 0 L 117 0 L 66 140 L 42 144 Z M 169 0 L 197 0 L 175 156 L 125 169 Z",white)
    }
    fade(0.37) {
        path("M 0 24 C 42 9 72 39 120 24 C 155 13 205 37 240 20 L 240 0 L 0 0 Z",white)
        stroke("M 18 30 Q 31 28 47 33 M 129 28 Q 136 26 151 27 M 212 33 L 224 31",white,2)
    }
    fade(0.36) {
        shoal(20,89,8,blue);shoal(37,81,5,blue);shoal(39,94,4,blue)
        shoal(211,121,5,blue);shoal(230,114,8,blue)
    }
    path("M 0 128 Q 16 118 29 145 Q 45 142 72 180 L 160 178 C 197 158 214 123 240 135 L 240 212 L 0 212 Z",0x158fc0)
    kelp(14,194,1.08,0x126e99,0x1086a6)
    kelp(225,203,1.21,0x106c9e,0x1386b3)
    kelp(43,203,0.72,0x117799,0x198aa9)
    kelp(204,203,0.74,0x117899,0x199db6)
    path("M 0 162 Q 24 143 55 178 Q 118 206 192 172 Q 228 143 240 163 L 240 212 L 0 212 Z",0x105b87)
    kelp(3,201,1,0x11b999,0x96efaf)
    kelp(233,205,1.03,0x12b897,0x9cf7b0)
    coral(31,204,0.94);coral(219,204,0.79)
    kelp(53,209,0.45,0x4fd6a2,0xa4ffb6)
    kelp(195,208,0.45,0x49d6a8,0xa4ffb6)
    bubble(36,47,6.5);bubble(25,58,3);bubble(215,78,8);bubble(226,65,3.5)
    bubble(20,127,4.5);bubble(199,142,3)
    gleam(189,44,7);gleam(54,72,5);gleam(28,108,4)
    for (x,y) in [(16,72),(57,41),(207,54),(230,99),(41,130),(12,109),(211,100),(71,52),(196,65)] {
        dot(CGFloat(x),CGFloat(y),1.3,white)
    }
    let foam = "M -3 190 C 30 186 54 209 100 198 C 142 188 166 208 194 196 Q 222 187 243 191 L 243 300 L -3 300 Z"
    stroke(foam,0x72e4ed,7); stroke(foam,white,3)
    inside(foam) {gradient(193,246,[0xffefc9,snow,0xfff9e6])}
    box(0,233,240,63,0,0xfffdf3)
    stroke("M 0 232 L 240 232",0xf3daa5,1.4)
}


func fin() {
    let edge="M 42 69 C 27 54 9 48 4 61 C 0 71 12 75 8 79 C 0 95 24 99 44 85 Z"
    inside(edge) {gradient(55,96,[0xffe273,sun,0xff7850])}
    path(edge,0,ink,3.5)
    stroke("M 12 61 Q 18 60 22 64",snow,3)
    stroke("M 17 74 L 28 78 M 16 86 L 27 84",0xe97a26,2.8)
}
func jarBody() {
    mirror(91) {fin()}
    let shell="M 50 6 L 132 6 L 132 19 C 159 29 162 53 160 87 C 158 123 138 134 91 134 C 44 134 24 123 22 87 C 20 53 23 29 50 19 Z"
    inside(shell) {
        gradient(8,133,[0x5ebcd2,0xc0fffa,0x65e0ed,0x2baccf])
        path("M 48 18 Q 90 26 134 18 L 133 9 L 49 9 Z",0x409cbf)
        path("M 31 79 Q 38 119 90 121 Q 150 121 156 80 Q 154 129 91 130 Q 30 129 31 79",0x257aa8)
        path("M 35 53 Q 48 21 94 27 Q 151 24 149 63 Q 120 89 75 79 Q 34 71 35 53",0xb7f5ec)
        fade(0.5) {
            stroke("M 27 77 Q 26 43 45 30 M 152 50 Q 163 107 138 119",white,5)
            stroke("M 55 124 Q 95 135 128 124",0x78ffff,3.5)
        }
    }
    path(shell,0,ink,3.6)
    stroke("M 33 47 Q 36 35 49 29",white,6)
    dot(31,57,2.9,white)
    stroke("M 140 30 Q 145 34 146 38",white,3.2)
    box(44,3,94,13,6,0x74cfe1,ink,3)
    stroke("M 53 8 L 70 8",white,3)
}
func lid() {
    let s="M 5 13 Q 5 4 14 4 Q 50 0 86 4 Q 95 4 95 13 L 95 23 Q 95 30 88 30 L 12 30 Q 5 30 5 23 Z"
    inside(s) {
        gradient(3,28,[0xffed8b,0xffb73e,0xff8832])
        for u in stride(from: 13, to: 94, by: 9) {
            let x=CGFloat(u)
            box(x,12,3.4,12,1.7,0xe67a27)
            box(x+3,12,1.7,11,1,0xffd562)
        }
        box(14,6,42,3,1.5,snow);box(60,6,6,3,1.5,snow)
    }
    path(s,0,ink,3.4)
    box(3,24,94,8,4,0xff9742,ink,2.7)
    stroke("M 10 27 L 42 27",0xffec98,2.3)
}
sprite("JAR",182,138) {jarBody()}
sprite("LID",100,35) {lid()}
// The shutter slides under the fixed half and lifts at the mouth.
for stage in 1...6 {
    let t=CGFloat(stage)/6
    sprite("GATE\(stage)",104,45) {
        at(2,7) {
            oval(69,31,22,5,0x1c6482,ink,2)
            stroke("M 53 33 Q 68 37 88 32",0x7cf7ee,1.8)
            let travel=39*t
            saved {
                g.clip(to: normal(49,-7,50,42))
                g.translateBy(x: -travel,y: -3.7*t)
                g.rotate(by: -0.024*t)
                lid()
            }
            saved {
                g.clip(to: normal(-1,-2,51,38))
                lid()
            }
            stroke("M 50 4 L 50 29",ink,2.8)
            stroke("M 47 6 L 47 21",0xffe483,2)
            dot(50,27,3.8,0xffef9b,ink,1.8)
        }
    }
}
func face(_ style: Int) {
    mirror(41) {
        oval(10,20,7,3.8,0xff918e)
        stroke("M 7 19 L 6 21 M 12 19 L 11 21",0xff656e,1.1)
    }
    func eye(_ x: CGFloat,_ closed: Bool) {
        if closed {stroke("M \(x-6) 13 Q \(x) 4 \(x+6) 13",ink,3.7)}
        else {
            oval(x,10,6.2,8.2,ink)
            dot(x-1.5,6.6,2.45,white)
            dot(x+2,13,1.2,0x83b1d8)
        }
    }
    eye(17,style==1);eye(65,style != 0)
    if style==2 {
        path("M 33 14 Q 41 17 49 14 Q 48 27 41 27 Q 34 27 33 14 Z",ink,ink,1.5)
        oval(41,23,4.5,2.6,0xff8798)
    } else {
        stroke("M 35 15 C 36 22 46 22 47 15",ink,3.1)
    }
}
sprite("SMILE",82,30) {face(0)}
sprite("BLINK",82,30) {face(1)}
sprite("WINK",82,30) {face(2)}
func pellet(_ c: Int,_ accent: Int,_ edge: Int) {
    dot(5.5,5.5,4.9,accent,edge,1.2)
    oval(5.4,4.6,4,3.7,c)
    oval(4,3.3,1.7,1.2,0xfffee0)
}
let grains = [(0xffcc40,0xff8e25,0xaf4d29),(0xff9744,0xff612e,0xb64227),(0xffec83,0xffb542,0xb86530),
              (0xff8191,0xf74759,0x9e273d),(0xff9d77,0xf65a49,0xa5304a),(0xffc3a4,0xff7d76,0xae3f4a),
              (0x57e6ff,0x3383ed,0x22528e),(0x98efff,0x5daaff,0x2767aa),(0x96aaff,0x587af6,0x3a4d9e)]
for (i,c) in grains.enumerated() {
    sprite("GRAIN\(i)",11,11) {pellet(c.0,c.1,c.2)}
}
func whale() {
    let body = "M 119 91 C 103 114 68 115 42 107 C 6 97 -8 61 16 30 C 36 4 82 2 106 24 C 128 43 122 67 141 62 C 154 59 151 48 147 43 Q 129 39 133 20 Q 150 14 157 30 Q 160 11 179 9 Q 185 32 163 42 C 167 68 150 89 119 91 Z"
    inside(body) {
        gradient(9,111,[0x82e8ff,0x3da1ff,0x2872e2,0x2142ae])
        path("M -4 77 C 26 56 68 101 112 82 Q 144 77 160 59 Q 150 90 123 93 Q 112 115 38 115 L 0 106 Z",0xd9fbff)
        stroke("M 14 84 Q 31 104 54 104 M 86 104 Q 108 99 115 89",0xa0d9f8,3)
        stroke("M 21 37 Q 38 13 73 16 M 166 24 L 174 16",0x98eaff,5)
        stroke("M 28 29 Q 34 23 43 22",white,5)
        dot(51,20,2.7,white)
        dot(96,32,4,0x8fe3ff);dot(107,40,3,0x8fe3ff);dot(97,43,2,0x90d7ff)
    }
    path(body,0,ink,3.8)
    path("M 97 74 C 120 74 127 107 103 99 Q 91 94 88 82",0x318bf8,ink,3.3)
    stroke("M 101 79 Q 109 82 111 88",0x89dfff,3)
    path("M 51 10 Q 62 6 73 11 Q 64 16 51 10 Z",blue)
}
sprite("WHALE",184,116) {whale()}
sprite("SPOUT",86,51) {
    path("M 36 49 Q 34 27 14 29 C -5 30 1 5 19 11 Q 34 16 40 32 Q 42 5 63 3 C 86 0 91 26 72 26 Q 52 24 50 49",0x68e9ff,ink,3)
    stroke("M 10 20 Q 12 15 20 17 M 55 13 Q 65 4 73 12 M 43 43 L 46 35",white,4)
}
sprite("BUBBLE",26,26) {bubble(13,13,12)}
sprite("FIZZ",14,14) {bubble(7,7,6.6)}
sprite("SPARK",18,22) {gleam(9,11,11,snow)}
sprite("HEART",20,19) {
    path("M 10 17 Q -4 8 4 3 Q 7 1 10 5 Q 16 -1 18 6 Q 19 11 10 17 Z",0xff697a,ink,1.8)
    dot(6,6,1.6,snow)
}
func star() {
    let s="M 59 11 Q 69 -4 79 11 L 94 39 L 126 44 Q 143 48 131 63 L 107 86 L 112 116 Q 115 137 96 128 L 69 114 L 42 128 Q 23 137 26 116 L 31 86 L 7 63 Q -5 48 12 44 L 44 39 Z"
    inside(s) {
        gradient(4,128,[0xffec73,0xffbb29,0xff9433])
        stroke(s,0xe86a28,18)
        stroke("M 11 55 L 49 48 L 66 16 M 36 114 L 38 101 M 88 43 L 94 49 L 119 53",0xffed94,4.8)
        dot(62,39,3.3,0xfffaac);dot(75,29,2.4,0xfffdbf)
        for (x,y) in [(25,62),(34,70),(109,66),(49,103),(92,100),(67,95),(100,60)] {
            dot(CGFloat(x),CGFloat(y),3,0xf88335)
        }
    }
    path(s,0,ink,3.5)
}
sprite("STAR",138,136) {star()}
sprite("SUDS",61,35) {
    path("M 12 31 C -3 30 0 10 15 13 C 21 -1 39 -2 42 13 C 60 3 66 28 50 30 Z",0xc1faff,blue,2.3)
    stroke("M 8 21 Q 10 16 17 18 M 21 13 Q 27 4 34 10 M 44 18 Q 49 14 53 18",white,4)
}
sprite("SPOT",20,19) {
    fade(0.76) {
        path("M 3 16 Q -3 6 6 6 Q 10 -4 16 6 Q 25 15 12 17 Z",0x278f7b,0x137066,1.5)
        dot(9,8,2,0x92de88)
    }
}


func net() {
    stroke("M 90 82 L 147 139",ink,17)
    stroke("M 90 82 L 147 139",sun,10)
    stroke("M 112 101 L 144 133",0xffea85,3)
    stroke("M 101 93 L 111 103",ink,19);stroke("M 101 93 L 111 103",0x90f5e2,13)
    let rim = "M 7 59 C 3 -12 114 -10 114 51 C 114 91 49 133 16 100 Q 6 89 7 59 Z"
    fade(0.55) {path(rim,0xc6ffff)}
    inside(rim) {
        for j in stride(from: -108, to: 124, by: 13) {
            stroke("M \(j) 0 L \(j+115) 118 M \(j+115) 0 L \(j) 118",0x5cc5d2,1.9)
        }
    }
    path(rim,0,blue,2.7)
    saved {
        g.translateBy(x: 61,y: 55)
        g.rotate(by: -0.58)
        oval(0,0,56,44,0,ink,14)
        oval(0,0,56,44,0,0xff725c,7.5)
        stroke("M -48 -24 Q -30 -44 -4 -44 M 8 -44 L 13 -43",0xffd1a0,3)
    }
}
func guppy() {
    path("M 13 17 Q -3 -4 3 18 Q -4 38 13 23 Z",0xff8741,ink,2.3)
    path("M 15 11 Q 14 -1 29 7 Q 49 10 48 21 Q 45 35 23 32 Q 2 29 15 11 Z",sun,ink,2.6)
    path("M 21 8 Q 13 15 19 30 L 25 31 Q 19 16 27 8 Z M 31 8 Q 25 15 31 31 L 36 30 Q 31 18 37 11 Z",snow)
    oval(24,23,6,3.5,0xff7138,0xc15b2c,1)
    dot(39,18,3.7,ink);dot(38,17,1.2,white)
    stroke("M 41 24 Q 43 26 45 24",ink,1.5)
}
sprite("NET",158,150) {net()}
sprite("GUPPY",51,37) {guppy()}
let fishColors = [(0xffbd72,0xf35b76),(0x55dff8,0x7279f7),(0xfbc84c,0xf67955),
                  (0xcb8bfc,0xf2cbf9),(0xf1e6d1,0xea5e51),(0x78e6c7,0x159fac)]
for (i,c) in fishColors.enumerated() {
    sprite("PET\(i)",80,54) {
        if i==3 {
            for x in [24,34,46,56] {
                let tentacle = "M \(x) 31 C \(x+9) 41 \(x-9) 43 \(x) 50"
                stroke(tentacle,ink,7);stroke(tentacle,c.1,3)
            }
            let cap="M 12 29 C 16 -5 64 -5 68 29 Q 68 42 55 36 Q 48 43 40 36 Q 32 43 25 36 Q 12 42 12 29 Z"
            inside(cap) {gradient(3,38,[c.1,c.0,0x9164ee])}
            path(cap,0,ink,2.7)
            stroke("M 23 15 Q 27 10 33 10",white,3)
            at(22,18,0.45) {face(0)}
        } else {
            path("M 28 26 C 11 12 -4 9 6 28 Q -3 51 28 35 Z",c.1,ink,2.8)
            stroke("M 10 23 L 18 28 M 10 35 L 16 33",snow,1.8)
            path("M 32 16 Q 30 -3 55 8 L 62 20 Z",c.1,ink,2.8)
            let body="M 20 29 C 25 8 60 3 73 22 Q 85 39 59 46 Q 28 51 20 29 Z"
            inside(body) {
                gradient(8,46,[0xfffce5,c.0,c.0])
                path("M 20 31 Q 53 45 77 33 L 75 52 L 19 52 Z",snow)
                if i==1 || i==5 {
                    path("M 18 20 Q 43 16 55 25 Q 48 31 20 34 Z",c.1)
                    stroke("M 24 28 L 50 25",white,2)
                } else {
                    dot(52,11,9,c.1);oval(27,30,6,10,c.1)
                }
            }
            path(body,0,ink,2.8)
            path("M 47 32 Q 31 26 34 36 Q 38 44 47 36",c.1,ink,2)
            oval(62,25,4.6,5.8,ink);dot(61,23,1.8,white)
            oval(60,34,4,2,0xff8e8c)
            stroke("M 68 32 Q 71 35 74 31",ink,1.8)
        }
    }
}
sprite("FRY",32,24) {
    saved {g.translateBy(x: 32,y: 0);g.scaleBy(x: -0.61,y: 0.61);guppy()}
}
sprite("BOWL",168,150) {
    let bowl = "M 30 14 L 138 14 C 184 62 169 120 129 139 Q 84 150 39 139 C -1 120 -16 62 30 14 Z"
    inside(bowl) {
        gradient(10,140,[0xeefff6,0xc1faff,0x71d4db])
        let water="M 0 47 Q 39 34 84 44 Q 131 55 168 41 L 168 150 L 0 150 Z"
        inside(water) {gradient(40,141,[0x5bdcf2,0x169ad5,0x176fc4])}
        stroke(water,snow,3)
        kelp(35,134,0.52,0x1bab8e,0x92f386);coral(129,133,0.67)
        path("M 5 123 Q 49 114 84 124 Q 135 131 162 115 L 168 150 L 0 150 Z",0xffd991)
        stroke(bowl,0xa5f4f4,11)
        stroke("M 33 25 Q 19 40 17 56 M 151 71 Q 149 93 139 104",white,6)
        dot(16,68,3.2,white);bubble(118,62,5);bubble(52,96,3)
    }
    path(bowl,0,ink,3.8)
    box(23,3,122,15,7,0x78ddf5,ink,3.5)
    stroke("M 34 8 L 109 8",white,3)
}
sprite("TAB",46,47) {
    box(1.5,3,43,43,13,0xd58d38,ink,1.8)
    box(1.5,1,43,42.5,12,0xffd86b,ink,2)
    stroke("M 8 11 Q 10 5 16 5 L 28 5",0xfff4a5,2.5)
}
sprite("FOOD",30,28) {
    at(15,14,0.87,-0.21) {
        box(-10,-7,20,18,5,0xc3fcf7,ink,2.1)
        box(-9,-12,18,6,2,sun,ink,2)
        for (x,y) in [(-5,5),(0,5),(5,5),(-3,0),(3,0)] {dot(CGFloat(x),CGFloat(y),2.3,0xff9f27,0xd75b2d,0.9)}
        stroke("M -7 -3 L -7 0",white,1.7)
    }
}
sprite("AIR",30,28) {
    for (x,y,r) in [(10,17,8),(21,7,5),(23,21,3)] {
        dot(CGFloat(x),CGFloat(y),CGFloat(r),0x55cdfc,ink,2)
        dot(CGFloat(x)-CGFloat(r)*0.3,CGFloat(y)-CGFloat(r)*0.3,CGFloat(r)*0.29,white)
    }
}
sprite("CLEAN",30,28) {
    path("M 15 2 L 19 9 L 28 11 L 22 17 L 23 26 L 15 22 L 7 26 L 8 17 L 2 11 L 11 9 Z",0xffac41,ink,2)
    dot(12,14,1.4,ink);dot(18,14,1.4,ink)
    stroke("M 13 17 Q 15 19 17 17",ink,1.2)
}
sprite("FISH",30,28) {
    path("M 8 12 L 2 7 L 2 21 L 8 16 Q 16 29 28 14 Q 18 -1 8 12 Z",0xff8863,ink,2.2)
    stroke("M 15 8 Q 11 14 15 20",snow,3)
    dot(21,13,1.7,ink)
}
sprite("RADIO",18,16) {
    stroke("M 2 5 Q 9 -1 16 5 M 5 8 Q 9 5 13 8",ink,2.2)
    dot(9,12,1.8,ink)
}
sprite("LOOK",18,16) {
    dot(7,6.5,4.9,0,ink,2.2)
    stroke("M 11 10 L 15 14",ink,2.8)
}
sprite("TILT",20,18) {
    at(10,9,1,0.4) {
        box(-4.5,-6.4,9,12.8,2,0x60ded2,ink,1.8)
        dot(0,3,0.95,ink)
        stroke("M -8 0 L -8 3 M 8 0 L 8 -3",blue,1.8)
    }
}
sprite("TOUCH",18,18) {
    stroke("M 5 9 Q 0 8 2 12 L 7 16 L 14 16 L 16 10 Q 16 8 9 7 L 9 3 Q 7 0 5 3 L 5 10",ink,1.8)
}
for (i,c) in [0xffb531,0xff6771,0x4bcdf9].enumerated() {
    sprite("COLOR\(i)",24,24) {
        dot(12,12,8.4,c,ink,1.6);oval(10,9,2.9,1.7,white)
    }
}
sprite("CHECK",26,26) {
    dot(13,13,12,0,ink,1.8)
    stroke("M 8 13 L 12 17 L 18 9",ink,2.5)
}
sprite("INFINITY",42,24) {
    let loop="M 21 12 C 15 3 12 3 9 5 C 1 9 5 23 15 17 C 20 14 24 5 30 5 C 40 5 40 19 31 19 C 27 19 24 16 21 12"
    stroke(loop,ink,5)
    stroke(loop,0xffb232,2.1)
}
let words = [
    ("SEARCH","Searching"),("TANK","Tank"),("MOTION","Motion"),("TOUCH_ONLY","Touch"),
    ("FEED_TAB","Feed"),("AIR_TAB","Air"),("CLEAN_TAB","Clean"),("FISH_TAB","Fish"),
    ("POUR","Tilt to pour"),("PREVIEW","Tilt to try"),("FLOW","Pouring"),("TEST","Tap to try"),("FEED","Tap to feed"),
    ("PUMP","Tap to pump"),("OXYGEN","Oxygen"),("SCRUB","Tap to clean"),("WIPE","Wipe glass"),
    ("PRESS","Pump down"),("WIPING","Wiping"),("DIP","Dip then lift"),("LIFT","Lift to scoop"),
    ("RETURN","Tilt to return"),("BUBBLES","Pumping"),("EMPTY","Tank empty"),("MISSED","Try closer"),
    ("CLARITY","Clear"),("SCOOP","Tap to scoop"),("RELEASE","Tap to release"),("BUSY","Tank full"),
    ("MOVING","Moving fish..."),("DIAG","Link test in progress"),("FIND","Finding tank"),
    ("KOI","Ember Koi"),("TETRA","Neon Tetra"),("GOLD","Gold Fin"),("JELLY","Moon Jelly"),
    ("PEARL","Pearl Koi"),("REEF","Reef Blue")]
for (i,word) in words.enumerated() {
    let size:CGFloat = i < 8 ? 12 : 13
    let font=CTFontCreateWithName("ArialRoundedMTBold" as CFString,size,nil)
    let line=CTLineCreateWithAttributedString(NSAttributedString(string:word.1,attributes:[.init(kCTFontAttributeName as String):font]))
    let w=Int(ceil(CTLineGetTypographicBounds(line,nil,nil,nil)))+2
    sprite(word.0,w,18) {text(word.1,CGFloat(w)/2,13,size,ink)}
}
for (i,d) in "0123456789ABCDEF".enumerated() {
    sprite("HEX\(i)",10,18) {text(String(d),5,13,12,ink)}
}
for (i,d) in "0123456789%".enumerated() {
    sprite("NUM\(i)",i==10 ? 18 : 12,24) {text(String(d),i==10 ? 9 : 6,19,20,ink)}
}
header += "    ART_SIZE=\(bytes.count)\n};\n"
try bytes.write(to: URL(fileURLWithPath:"main/reef.bin"),options:.atomic)
try header.write(toFile:"main/reef_art.h",atomically:true,encoding:.utf8)
print("Reef data: \(bytes.count) bytes")
