// Prints the text in a picture, a line each, with its place (0 to 1 from the top left): to check a screenshot in a log.
import AppKit
import Vision

let image = NSImage(contentsOfFile: CommandLine.arguments[1])!.cgImage(forProposedRect: nil, context: nil, hints: nil)!
print("\(image.width) x \(image.height)")

for orientation in [CGImagePropertyOrientation.up, .right, .left] {
    let request = VNRecognizeTextRequest()
    try VNImageRequestHandler(cgImage: image, orientation: orientation).perform([request])
    let lines = request.results ?? []

    if lines.count > 5 || orientation == .left {
        print("orientation \(orientation.rawValue)")
        for line in lines {
            let b = line.boundingBox
            print(String(format: "%.2f %.2f  ", b.minX, 1 - b.maxY) + (line.topCandidates(1).first?.string ?? ""))
        }
        break
    }
}
