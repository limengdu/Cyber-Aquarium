import Foundation
import CoreGraphics
import CoreText

let ink = 0x103853, blue = 0x145674, snow = 0xfffbe8, white = 0xffffff
let sun = 0xffac36, peach = 0xff725c, mint = 0x9cf4e2, lagoon = 0x38cde0
let space = CGColorSpaceCreateDeviceRGB()
var g: CGContext!
var bytes = Data()
var header = "#pragma once\n\n// Byte offsets in lagoon data, exported by art/lagoon.swift.\nenum {\n"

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
    let base=bytes.count
    if !bg {
        precondition(w<255 && h<256)
        bytes.append(UInt8(w))
        bytes.append(UInt8(h))
        bytes.append(Data(count:h*4))
    }
    for y in 0..<h {
        if !bg {
            let offset=bytes.count-base
            precondition(offset<65536)
            bytes[base+2+y*2]=UInt8(offset>>8)
            bytes[base+3+y*2]=UInt8(offset&255)
        }
        let src = data.advanced(by: 4*y*w)
        var first = w, end = 0
        for x in 0..<w {
            let p = src.advanced(by: x*4)
            if p[3] == 0 {precondition(!bg);continue}
            if !bg && x >= end {
                first = min(first,x)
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
        if !bg {
            // Store visible row limits separately so redraw planning skips transparent margins.
            let edge=base+2+2*h+2*y
            bytes[edge]=UInt8(first)
            bytes[edge+1]=UInt8(end)
            bytes.append(255)
        }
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
func pellet(_ c: Int,_ accent: Int,_ edge: Int) {
    dot(5.5,5.5,4.9,accent,edge,1.2)
    oval(5.4,4.6,4,3.7,c)
    oval(4,3.3,1.7,1.2,0xfffee0)
}
let grains = [(0xffcc40,0xff8e25,0xaf4d29),(0xff9744,0xff612e,0xb64227),(0xffec83,0xffb542,0xb86530),
              (0xff8191,0xf74759,0x9e273d),(0xff9d77,0xf65a49,0xa5304a),(0xffc3a4,0xff7d76,0xae3f4a),
              (0x57e6ff,0x3383ed,0x22528e),(0x98efff,0x5daaff,0x2767aa),(0x96aaff,0x587af6,0x3a4d9e)]
func guppy() {
    path("M 13 17 Q -3 -4 3 18 Q -4 38 13 23 Z",0xff8741,ink,2.3)
    path("M 15 11 Q 14 -1 29 7 Q 49 10 48 21 Q 45 35 23 32 Q 2 29 15 11 Z",sun,ink,2.6)
    path("M 21 8 Q 13 15 19 30 L 25 31 Q 19 16 27 8 Z M 31 8 Q 25 15 31 31 L 36 30 Q 31 18 37 11 Z",snow)
    oval(24,23,6,3.5,0xff7138,0xc15b2c,1)
    dot(39,18,3.7,ink);dot(38,17,1.2,white)
    stroke("M 41 24 Q 43 26 45 24",ink,1.5)
}
let fishColors = [(0xffbd72,0xf35b76),(0x55dff8,0x7279f7),(0xfbc84c,0xf67955),
                  (0xcb8bfc,0xf2cbf9),(0xf1e6d1,0xea5e51),(0x78e6c7,0x159fac)]

func fan(_ x:CGFloat,_ y:CGFloat,_ scale:CGFloat,_ tone:Int,_ tip:Int) {
    at(x,y,scale) {
        for (dx,h) in [(-37,37),(-22,68),(4,80),(28,62),(40,35)] {
            saved {
                g.rotate(by:CGFloat(dx)/65)
                let stem="M 0 0 Q -20 -24 -10 -\(h) Q 3 -\(h+24) 9 -\(h-1) Q 15 -29 0 0 Z"
                path(stem,tone,0x127491,2.4)
                stroke("M 0 -8 Q -4 -32 0 -\(h-3)",tip,3)
            }
        }
    }
}
func rock(_ x:CGFloat,_ y:CGFloat,_ w:CGFloat,_ h:CGFloat,_ dark:Int,_ light:Int) {
    saved {
        g.translateBy(x:x,y:y)
        g.scaleBy(x:w/52,y:h/36)
        let s="M -52 2 Q -44 -30 -24 -32 C 7 -43 36 -36 52 2 Z"
        path(s,dark)
        inside(s) {
            path("M -55 -4 Q -28 -22 -1 -16 Q 21 -10 38 -25 L -12 -48 L -58 -32 Z",light)
            oval(-17,-23,6,3,0x5dcbcb)
            oval(-4,-21,2,1.7,0x5dcbcb)
        }
    }
}
func sponge(_ x:CGFloat,_ y:CGFloat,_ scale:CGFloat) {
    at(x,y,scale) {
        for (dx,dy,angle) in [(-14,4,-0.3),(2,-8,0.02),(18,10,0.34)] {
            at(CGFloat(dx),CGFloat(dy),1,CGFloat(angle)) {
                let s="M -9 12 L -13 -33 Q -2 -43 13 -33 L 10 12 Z"
                inside(s) {gradient(-36,8,[0xffa7cb,0xcb67ce,0x843bb6])}
                path(s,0,0x753f99,3)
                oval(0,-34,13,6,0xffaed8,0x753f99,3)
                oval(0,-34,8,3,0x8b479a)
                stroke("M -7 -23 L -6 -15",0xffcea5,3.6)
            }
        }
    }
}
func scallop() {
    let outline="M -9 9 C -34 4 -44 -14 -33 -18 C -34 -30 -23 -30 -19 -29 Q -12 -42 0 -34 Q 14 -42 22 -28 Q 35 -30 35 -17 C 45 -4 32 5 9 10 Z"
    inside(outline) {gradient(-36,9,[0xffd3ef,0xfb92c1,0xde5498])}
    path(outline,0,0x763e76,3.2)
    for v in [-30,-17,0,17,30] {
        stroke("M 0 7 Q \(v/2) -6 \(v) -\(30-abs(v)/3)",0xffcfdb,2.6)
    }
    oval(0,10,37,10,0xca6cac,0x713873,3)
    dot(0,0,14,0xafddff,0x713873,2)
    dot(-2,-2,11,0xfffbff)
    dot(-5,-6,3.6,white)
    let lip="M -38 9 Q -4 16 38 9 Q 29 27 0 25 Q -29 27 -38 9 Z"
    path(lip,0xffa2c0,0x793c71,3)
    stroke("M -25 15 Q -8 21 18 17",0xffdfd4,3)
    gleam(15,-13,10)
}
func airIcon() {
    for (x,y,r) in [(10,17,8),(21,7,5),(23,21,3)] {
        dot(CGFloat(x),CGFloat(y),CGFloat(r),0x55cdfc,ink,2)
        dot(CGFloat(x)-CGFloat(r)*0.3,CGFloat(y)-CGFloat(r)*0.3,CGFloat(r)*0.29,white)
    }
}
func cleanIcon() {
    path("M 15 2 L 19 9 L 28 11 L 22 17 L 23 26 L 15 22 L 7 26 L 8 17 L 2 11 L 11 9 Z",0xffac41,ink,2)
    dot(12,14,1.4,ink); dot(18,14,1.4,ink)
    stroke("M 13 17 Q 15 19 17 17",ink,1.2)
}
func seabed() {
    gradient(0,425,[0xc6faed,0x86f4e8,0x38cde0,0x119ec8,0x126aaf])
    let rays=[(70,138,-112,38,299),(165,184,16,66,298),(300,413,142,311,340),
              (441,485,342,406,271),(589,668,529,677,355),(732,762,737,787,263)]
    for (x1,x2,x3,x4,y) in rays {
        inside("M \(x1) 0 L \(x2) 0 L \(x4) \(y) L \(x3) \(y) Z") {
            let colors=[color(white,0.42),color(white,0.01)]
            let ramp=CGGradient(colorsSpace:space,colors:colors as CFArray,locations:nil)!
            g.drawLinearGradient(ramp,start:.zero,end:CGPoint(x:0,y:y),options:[])
        }
    }
    fade(0.24) {
        path("M 0 65 C 84 77 168 36 243 57 C 344 99 428 48 509 54 Q 749 90 854 57 L 854 0 L 0 0 Z",white)
    }
    fade(0.5) {
        path("M 0 54 C 98 35 145 74 229 53 C 319 27 374 73 452 50 C 529 29 618 67 693 50 Q 766 35 854 51 L 854 0 L 0 0 Z",white)
        stroke("M 33 63 Q 68 55 107 63 M 232 66 Q 259 56 292 59 M 468 60 Q 500 52 520 56 M 754 55 Q 787 53 812 58",white,4)
    }
    fade(0.26) {
        for (x,y,z) in [(45,144,13),(78,132,8),(83,157,6),(102,143,4),(625,227,8),(643,216,4),(653,229,6),(345,268,8),(328,261,5),(325,275,4)] {
            shoal(CGFloat(x),CGFloat(y),CGFloat(z),blue)
        }
    }
    path("M 0 266 C 83 236 102 314 179 306 C 254 302 300 380 404 377 C 552 385 579 309 676 318 C 756 314 764 221 854 240 L 854 453 L 0 453 Z",0x169ec0)
    for i in 0..<2 {
        saved {
            if i==1 {g.translateBy(x:854,y:0);g.scaleBy(x:-1,y:1)}
            kelp(29,389,i==0 ? 2.75:2.95,0x118ab1,0x1fa7be)
            kelp(137,395,i==0 ? 1.16:1.45,0x1185aa,0x139bb7)
            kelp(214,402,0.72,0x1385ad,0x1998b4)
            rock(113,393,88,49,0x0c779c,0x1389a8)
        }
    }
    path("M 0 310 Q 64 303 125 374 Q 219 354 306 394 C 457 432 558 387 639 386 C 736 379 762 321 854 332 L 854 449 L 0 449 Z",0x0a739b)
    path("M 0 386 Q 125 350 213 407 Q 381 425 483 399 Q 621 374 694 413 Q 789 371 854 383 L 854 464 L 0 464 Z",0x105e88)
    kelp(68,392,2.13,0x087993,0x10a5ac)
    kelp(807,392,2.25,0x0d728e,0x1398ae)
    fan(13,391,1.1,0x10bb95,0x84edac)
    fan(741,415,0.92,0x14b594,0x82f7b7)
    kelp(819,403,2,0x11b996,0x84f5b2)
    coral(85,405,2.25)
    coral(784,419,2.4)
    coral(693,421,1.23)
    kelp(153,419,1.03,0x27ca9b,0xc5f8af)
    rock(49,418,75,48,0x174f79,0x2586a3)
    rock(810,420,71,47,0x134f74,0x2684a1)
    sponge(30,397,1.03)
    sponge(844,405,1.13)
    fan(200,426,0.52,0x0ab2a2,0x61ebbc)
    fan(651,420,0.5,0x08b1a3,0x6defbc)
    let sand="M -5 398 C 61 381 91 427 200 415 Q 268 406 353 418 C 486 441 555 392 651 411 C 738 426 781 380 859 400 L 859 488 L -5 488 Z"
    stroke(sand,0x64dbe5,10);stroke(sand,white,5)
    inside(sand) {
        gradient(394,464,[0xffebbd,snow,0xfffdf2])
        for (x,y,r) in [(22,428,5),(34,423,2),(94,445,3),(106,449,2),(121,425,3),(249,423,2),(433,447,3),(444,441,2),(800,436,3),(814,414,4),(828,410,2),(734,448,2)] {
            oval(CGFloat(x),CGFloat(y),CGFloat(r),CGFloat(r)*0.72,0xf9d292)
        }
    }
    oval(67,417,42,6,0xf7cc96)
    at(51,400,0.66,-0.29) {scallop()}
    at(95,408,0.38,0.34) {scallop()}
    oval(778,417,45,7,0xf7cc96)
    at(778,392,1.07,0.14) {scallop()}
    for (x,y,r) in [(39,198,9),(53,183,4),(793,151,11),(808,134,5),(248,328,4),(369,94,6),(364,82,2),(482,352,5),(597,119,4),(172,213,6),(745,263,6)] {
        bubble(CGFloat(x),CGFloat(y),CGFloat(r))
    }
    for (x,y,r) in [(780,78,9),(487,127,6),(264,77,8),(28,231,6),(193,315,8),(635,325,6),(70,113,5),(811,245,8),(535,372,6),(385,208,5),(105,376,6)] {
        gleam(CGFloat(x),CGFloat(y),CGFloat(r))
    }
    fade(0.72) {
        for i in 0..<56 {
            dot(CGFloat((i*181+43)%839)+7,CGFloat((i*i*17+53*i+7)%296)+80,i%4==0 ? 2:1.2,white)
        }
    }
    at(134,434,1.16) {airIcon()}
    text("Oxygen",216,457,21,ink)
    at(467,434,1.16) {cleanIcon()}
    text("Clarity",545,457,21,ink)
    for x:CGFloat in [267,593] {
        box(x,441,107,16,8,0xcfe5db,ink,2.4)
    }
    at(707,6,0.98) {guppy()}
    text("Fish",803,32,21,ink)
}
sprite("SEA",854,480) {seabed()}
sprite("HEART",20,19) {
    path("M 10 17 Q -4 8 4 3 Q 7 1 10 5 Q 16 -1 18 6 Q 19 11 10 17 Z",0xff697a,ink,1.8)
    dot(6,6,1.6,snow)
}
for i in 0..<3 {
    sprite("SPOT\(i)",32,28) {
        fade(0.44+0.16*CGFloat(i)) {
            at(16,14,0.6+CGFloat(i)*0.29) {
                path("M -8 7 Q -14 -2 -6 -3 Q -2 -12 6 -4 Q 14 5 2 8 Z",0x278f7b,0x137066,1.5)
                dot(-1,-1,2,0x92de88)
                dot(9,-7,1.5,0x278f7b)
                dot(-8,-6,1,0x137066)
            }
        }
    }
}


func pet(_ i:Int,_ frame:Int) {
    let c=fishColors[i], f=CGFloat(frame==3 ? 0 : frame-1)
    if i==3 {
        at(40,30) {
            for j in 0..<5 {
                let x=(j-2)*10
                let end=x+Int(f*4)+((j%2==1) ? -1:1)
                let y=j%2==0 ? 21:24
                let s="M \(x) 0 C \(x+10) 8 \(end-9) 17 \(end) \(y)"
                stroke(s,ink,6.3);stroke(s,j%2==1 ? 0xeab3fc:0xffd3fe,3.5)
            }
        }
        let cap="M 11 30 C 12 -5 66 -6 69 30 Q 68 41 55 36 Q 48 42 40 36 Q 32 42 25 36 Q 11 41 11 30 Z"
        inside(cap) {
            gradient(3,40,[0xffe1ff,0xd5a3ff,0xbf7df8,0x9562ed])
            stroke("M 12 31 Q 20 34 25 30 Q 32 36 40 30 Q 48 36 56 30 Q 60 33 69 30",0xe69cff,3)
            dot(51,13,2.6,0xf1c1fa);dot(57,16,1.5,snow)
            stroke("M 24 14 Q 27 10 34 10",white,3.8)
            dot(39,9.7,1.4,white)
        }
        path(cap,0,ink,2.55)
        at(21.5,18,0.45) {face(frame==3 ? 2:0)}
        return
    }
    let body="M 22 30 C 24 11 56 3 70 17 C 84 32 74 47 54 48 Q 32 49 22 30 Z"
    at(29,30) {
        saved {
            g.rotate(by:f*0.17)
            g.scaleBy(x:1-abs(f)*0.06,y:1-abs(f)*0.12)
            let tail=i==5 || i==1 ? "M 2 -2 Q -30 -27 -21 -1 Q -33 26 2 4 Z":"M 2 -2 C -12 -16 -29 -23 -22 0 Q -30 25 2 5 Z"
            inside(tail) {gradient(-15,14,[c.1,c.1,c.0])}
            path(tail,0,ink,2.65)
            stroke("M -17 -5 L -12 -2 M -18 6 L -12 4",snow,1.6)
        }
    }
    let crest=i==1 || i==5 ? "M 32 18 Q 18 -1 52 9 L 59 16 Z":"M 32 17 Q 28 -2 55 8 L 65 18 Z"
    path(crest,c.1,ink,2.6)
    stroke("M 39 9 Q 45 8 49 10",0xffdfba,1.5)
    path("M 37 40 Q 29 58 55 45",c.1,ink,2.25)
    inside(body) {
        gradient(10,47,[0xfffdea,c.0,c.0,c.1])
        path("M 19 29 Q 55 48 80 32 L 79 52 L 23 53 Z",snow)
        if i==1 || i==5 {
            path("M 17 20 Q 42 17 56 25 Q 48 31 20 35 Z",c.1)
            stroke("M 25 28 L 50 25",white,1.9)
            dot(45,19,1.5,white)
        } else if i==2 {
            path("M 27 9 Q 39 20 28 43 L 33 45 Q 46 25 35 10 Z M 43 9 Q 54 21 45 41 L 50 43 Q 61 22 49 7 Z",snow)
            dot(28,23,4,c.1)
        } else {
            oval(53,12,10,9,c.1)
            oval(27,30,6.8,10,c.1)
            dot(36,22,2.5,c.1)
            if i==4 {dot(58,18,6,c.1);dot(39,29,3,c.1)}
        }
        stroke("M 36 16 Q 41 13 47 13",white,2.6)
        dot(51,13,1.35,white)
    }
    path(body,0,ink,2.65)
    at(47,32,1,f*0.16) {
        path("M 1 0 Q -18 -7 -13 5 Q -8 13 1 4",c.1,ink,1.95)
        stroke("M -10 2 L -7 3",snow,1.6)
    }
    if frame==3 {
        stroke("M 56 26 Q 61 19 66 26",ink,2.9)
    } else {
        oval(61,25,5.1,6.25,ink)
        dot(59.6,23,2.1,white);dot(62.7,27,0.95,0x99cef5)
    }
    oval(59,34,4.7,2.45,0xff8e8c)
    stroke("M 57 33 L 56.6 34.7 M 60 33 L 59.6 34.7",0xef6672,0.8)
    stroke("M 67 32 Q 70 36 74 31",ink,1.9)
}
for species in 0..<6 {
    let scale:CGFloat=[1.91,1.52,1.72,1.48,1.51,1.61][species]
    for pose in 0...3 {
        sprite("PET\(species)_\(pose)",Int(ceil(80*scale))+4,Int(ceil(59*scale))+4) {
            at(2,2,scale) {pet(species,pose)}
        }
    }
}
for i in 0..<5 {
    sprite("SPLASH\(i)",112,52) {
        let age=CGFloat(i)/4
        let radius=14+38*age
        fade(1-0.68*age) {
            oval(56,36,radius,3+age*4,0,0x4bd7df,2)
            oval(56,35,radius-1,3+age*4,0,white,2.4)
            if i>=2 {oval(56,35,radius-12,2+age*3,0,white,1.6)}
        }
        if i<3 {
            let height:CGFloat=[0.5,1.0,0.55][i]
            saved {
                g.translateBy(x:56,y:36)
                g.scaleBy(x:0.75+age*0.8,y:height)
                path("M -17 0 Q -9 -1 -18 -14 Q -20 -20 -14 -17 Q -8 -15 -3 -7 Q 3 1 12 -12 Q 17 -17 15 -10 Q 11 -2 19 0 Q 1 8 -17 0 Z",0x66e5ef,white,2)
            }
        }
        if i>0 && i<4 {
            let t=CGFloat(i-1)
            let lift:CGFloat=[0,4,-14][i-1]
            for (x,y,r) in [(-22,-22,3.3),(19,-19,2.8),(29,-11,1.7),(-14,-27,1.7)] {
                dot(56+CGFloat(x)*(1+0.24*t),36+CGFloat(y)-lift,CGFloat(r)-0.3*t,0x55dfe8,white,1.3)
            }
        }
    }
}
for (i,c) in grains.enumerated() {
    sprite("GRAIN\(i)",18,18) {at(0,0,1.6){pellet(c.0,c.1,c.2)}}
}
for (i,size) in [10,16,24,32].enumerated() {
    sprite("AIR\(i)",size,size) {bubble(CGFloat(size)/2,CGFloat(size)/2,CGFloat(size)/2)}
}
sprite("SPARK",19,23) {gleam(9.5,11.5,11,snow)}
sprite("RING",81,19) {
    oval(40,9,38,6,0,white,2);oval(40,9,26,4,0,0xb8faff,1.7)
}
for i in 0..<2 {
    sprite(i==0 ? "WAIT" : "LIVE",163,37) {
        at(1,6,1.6) {
            if i==0 {
                dot(7,6.5,4.7,0,ink,2)
                stroke("M 11 10 L 15 14",ink,2.6)
            } else {
                stroke("M 2 5 Q 9 -1 16 5 M 5 8 Q 9 5 13 8",ink,2.1)
                dot(9,12,1.7,ink)
            }
        }
        text(i==0 ? "Searching" : "Connected",96,26,21,ink)
    }
}
for (i,c) in "0123456789%".enumerated() {
    sprite("NUM\(i)",i==10 ? 20:14,30) {text(String(c),i==10 ? 10:7,23,22,ink)}
}
for i in 0..<3 {
    let colors=[[0x1faff6,0x6ceaff],[0x0eb49d,0x67ebbe],[0xff6452,0xffb650]][i]
    sprite("METER\(i)",103,12) {
        let s="M 6 0 L 97 0 C 105 0 105 12 97 12 L 6 12 C -2 12 -2 0 6 0 Z"
        inside(s) {gradient(0,11,[colors[1],colors[0]])}
        stroke("M 6 3 L 94 3",0xf0ffed,1.3)
    }
}
header += "    ART_SIZE=\(bytes.count)\n};\n"
let output=URL(fileURLWithPath:CommandLine.arguments[1])
try bytes.write(to: output.appendingPathComponent("lagoon.raw"))
try header.write(to:output.appendingPathComponent("lagoon_art.h"),atomically:true,encoding:.utf8)
