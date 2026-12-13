python src/spectral.py
if ($LASTEXITCODE){exit 1}
python -m assetkit.monster3d author legacy --monster monster.json render stage/data
if ($LASTEXITCODE){exit 1}
python src/lockcorpse.py
if ($LASTEXITCODE){exit 1}
python -m assetkit.monster3d author check --monster monster.json stage stage/data
if ($LASTEXITCODE){exit 1}
python src/sheet4.py
