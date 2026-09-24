"""Static guard: keep every OpenGL draw entry point inside the instrumented renderer wrapper."""
import re
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "FoxAndRose"
calls = []
pattern = re.compile(r"\b(gl(?:MultiDraw\w*|Draw(?:Arrays|Elements|RangeElements|TransformFeedback)\w*))\s*\(")
for source in root.glob("*.cpp"):
    text = source.read_text(encoding="utf-8-sig")
    for match in pattern.finditer(text):
        calls.append((source.name, match.group(1)))
        assert source.name == "Renderer.cpp", f"Uninstrumented draw in {source}"
        wrapper = text.index("void Renderer::DrawTriangles(")
        wrapper_end = text.index("\n}", wrapper)
        assert wrapper < match.start() < wrapper_end, f"Draw outside DrawTriangles: {source}"
assert calls == [("Renderer.cpp", "glDrawArrays")], calls
print("PASS: all current OpenGL draw calls use Renderer::DrawTriangles.")
