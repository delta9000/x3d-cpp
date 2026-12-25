### Fixed

- `isRtpHeaderHeard` of the DIS nodes goes back to FALSE when a PDU comes without an RTP header. It stayed TRUE after the
  first one that had a header.
- `RigidBodyCollection.maxCorrectionSpeed` limits the speed at which overlapping bodies are moved apart. It was taken as
  a distance per solver step, which let them part many times faster.
- A NurbsTrimmedSurface no longer leaves triangles unconnected where points of its trimming loops differ only by rounding,
  as those of a weighted NurbsCurve2D can.
