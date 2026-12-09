"""TripoSG on an RGBA image (alpha given, so no background-removal model), hierarchical (skimage) extraction."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "TripoSG"))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "TripoSG", "scripts"))
import numpy as np, torch, trimesh
from huggingface_hub import snapshot_download
from triposg.pipelines.pipeline_triposg import TripoSGPipeline
from image_process import prepare_image
img, out, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 42
wdir = os.path.join(os.path.dirname(__file__), "weights", "TripoSG")
snapshot_download(repo_id="VAST-AI/TripoSG", local_dir=wdir)
pipe = TripoSGPipeline.from_pretrained(wdir).to("cuda", torch.float16)
pil = prepare_image(img, bg_color=np.array([1.0, 1.0, 1.0]), rmbg_net=None)
pil.save(out + ".input.png")
o = pipe(image=pil, generator=torch.Generator(device="cuda").manual_seed(seed), num_inference_steps=50,
         guidance_scale=7.0, use_flash_decoder=False, hierarchical_octree_depth=9).samples[0]
m = trimesh.Trimesh(o[0].astype(np.float32), np.ascontiguousarray(o[1]))
m.export(out)
print("TRIPOSG", out, len(m.vertices), len(m.faces), m.bounds.tolist())
