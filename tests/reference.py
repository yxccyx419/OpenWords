"""Prepare and verify disposable Office integration fixtures (python-docx, PyMuPDF)."""
import argparse
from pathlib import Path
import shutil
import zipfile
from xml.etree import ElementTree
import docx
import pymupdf

parser = argparse.ArgumentParser()
parser.add_argument("directory", type=Path)
parser.add_argument("--picture", type=Path, help="Prepare fixtures using this local PNG")
args = parser.parse_args()
root = args.directory
if args.picture:
    root.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.picture, root / "picture.png")
    ref = docx.Document()
    ref.sections[0].header.paragraphs[0].text = "Reference header"
    ref.add_paragraph("Opening paragraph").runs[0].font.name = "Georgia"
    ref.add_paragraph("First entry", "List Number")
    ref.add_paragraph("Second entry", "List Number")
    ref.add_page_break()
    ref.add_paragraph("Second page")
    ref.save(root / "reference.docx")
    long = docx.Document()
    for i in range(100):
        if i:
            long.add_page_break()
        long.add_paragraph(f"Page {i+1}")
        long.add_paragraph("A paragraph of text for scrolling and zoom. " * 30)
    long.save(root / "long.docx")
else:
    paragraph = docx.Document(root / "formatted.docx").paragraphs[0]
    assert paragraph.text == "A世界"
    assert all(run.bold and run.font.size.pt == 18 for run in paragraph.runs)
    styled = docx.Document(root / "styled.docx").paragraphs[0]
    assert styled.style.name == "Heading 1"
    colored = next(run for run in styled.runs if "世界" in run.text)
    assert str(colored.font.color.rgb) == "2162CE"
    assert 'w:fill="FFF078"' in colored._r.xml
    edited = docx.Document(root / "edited.docx")
    assert any(len(t.rows) == 3 and len(t.columns) == 3 for t in edited.tables)
    def dimensions(name):
        with zipfile.ZipFile(root / name) as archive:
            xml = ElementTree.fromstring(archive.read("word/document.xml"))
            extent = xml.find(".//{*}extent")
            return [int(extent.get(k)) for k in ("cx", "cy")]

    for old, new in zip(dimensions("original-size.docx"), dimensions("edited.docx")):
        assert abs(new / old - 1.5) < 0.01
    for name in ("before.pdf", "after.pdf"):
        with pymupdf.open(root / name) as pdf:
            assert len(pdf) == 2
            assert all("Reference header" in page.get_text() for page in pdf)
            text = " ".join(pdf[0].get_text().split())
            assert "1. First entry" in text and "2. Second entry" in text, text
            assert "Second page" in pdf[1].get_text()
            assert any("Georgia" in f[3] for f in pdf[0].get_fonts())
            if name == "after.pdf":
                assert pdf[0].get_images()
    print("Verified page breaks, headers, numbering, Georgia, edited table and resized embedded picture.")
