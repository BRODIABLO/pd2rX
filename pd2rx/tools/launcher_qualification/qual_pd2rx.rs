//! Disposable-install qualification of the real pd2rX Cathedral release (BRODIABLO/Diablo#1303).
//!
//! Not part of the launcher: it lives in a disposable launcher worktree and runs the launcher's own install engine
//! (`ops::run`) on the real packs of a real `dist/` served by the fixture HTTPS server into disposable folders.
//! `QUAL_R1`: dist of the bootstrap release, `QUAL_R2`: dist of the incremental one (one Cathedral pack and the
//! release-meta pack), `QUAL_R3`: dist of the one that changes shipped defaults. Every phase prints a `QUAL|<phase>|<facts>` line.

mod support;

use std::collections::{BTreeMap, BTreeSet};
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::AtomicBool;
use std::sync::Mutex;

use resurrected_launcher_lib::catalog::ReleaseManifest;
use resurrected_launcher_lib::contract::{
    Boundary, ErrorCode, FailAt, FaultInjector, FaultPoint, LauncherError, NoFaults, OperationKind,
};
use resurrected_launcher_lib::install::download::{self, Downloader};
use resurrected_launcher_lib::install::extract::SevenZip;
use resurrected_launcher_lib::install::ops::{self, Env, Report};
use resurrected_launcher_lib::install::plan::Request;
use resurrected_launcher_lib::install::preflight::SystemHost;
use resurrected_launcher_lib::install::transaction::Recovery;
use resurrected_launcher_lib::state::StateStore;
use support::*;

use OperationKind::*;

struct Rig {
    game: DisposableGame,
    server: FixtureServer,
    downloader: Downloader,
    seven_zip: SevenZip,
    _state_dir: tempfile::TempDir,
    state: Mutex<StateStore>,
    cancel: AtomicBool,
}

impl Rig {
    fn new() -> Self {
        let server = FixtureServer::start();
        let state_dir = tempfile::tempdir().unwrap();
        download::record_fresh_files_in_this_thread(true);
        Self {
            game: DisposableGame::new(),
            downloader: Downloader::with_tls(server.tls_config()),
            server,
            seven_zip: seven_zip(),
            state: Mutex::new(StateStore::open(state_dir.path())),
            _state_dir: state_dir,
            cancel: AtomicBool::new(false),
        }
    }

    fn env<'a>(&'a self, injector: &'a dyn FaultInjector) -> Env<'a> {
        Env {
            downloader: &self.downloader,
            seven_zip: &self.seven_zip,
            state: &self.state,
            host: &SystemHost,
            injector,
            cancel: &self.cancel,
        }
    }

    fn request<'a>(
        &'a self,
        kind: OperationKind,
        release: &'a FixtureRelease,
        installed: Option<&'a ReleaseManifest>,
    ) -> Request<'a> {
        Request {
            kind,
            d2r: self.game.d2r(),
            release: &release.manifest,
            release_sha256: sha256(&release.manifest_json),
            installed,
            earlier: &[],
            history: &[],
            acknowledge_save_breaking: true,
            consent_clean_install: false,
        }
    }

    fn run_with(
        &self,
        injector: &dyn FaultInjector,
        req: &Request,
    ) -> (Result<Report, LauncherError>, Vec<String>) {
        let before = self.server.hits().len();
        let result = ops::run(&self.env(injector), req);
        let hits = self.server.hits()[before..]
            .iter()
            .filter(|h| h.ends_with(".7z"))
            .map(|h| h.rsplit('/').next().unwrap().to_owned())
            .collect();
        (result, hits)
    }

    fn run(&self, req: &Request) -> (Result<Report, LauncherError>, Vec<String>) {
        self.run_with(&NoFaults, req)
    }

    fn installed_release(&self) -> Option<String> {
        let state = self.state.lock().unwrap();
        state
            .installed_releases()
            .iter()
            .find(|r| r.product_id.0 == "pd2rx")
            .map(|r| r.release_id.clone())
    }

    /// Serves every pack of the dist folders `dirs` and returns the release of `dir`, its packs pointed here.
    fn release(&self, dir: &Path) -> FixtureRelease {
        let manifest_json = fs::read(dir.join("release-manifest.json")).unwrap();
        let mut manifest = ReleaseManifest::parse(&manifest_json).unwrap();
        for pack in &mut manifest.packs {
            let name = pack.archive.url.rsplit('/').next().unwrap().to_owned();
            pack.archive.url = self.server.url(&format!("/{name}"));
        }
        FixtureRelease {
            manifest,
            manifest_json,
            archive: vec![],
            packs: vec![],
            payload: BTreeMap::new(),
        }
    }

    fn serve(&self, dir: &Path) {
        for entry in fs::read_dir(dir).unwrap() {
            let p = entry.unwrap().path();
            let name = p.file_name().unwrap().to_str().unwrap().to_owned();
            if name.starts_with("pack-") && name.ends_with(".7z") {
                self.server
                    .route(&format!("/{name}"), Reply::Body(fs::read(&p).unwrap()));
            }
        }
    }
}

fn env_dir(key: &str) -> PathBuf {
    PathBuf::from(std::env::var(key).unwrap_or_else(|_| panic!("set {key}")))
}

fn said(phase: &str, facts: String) {
    eprintln!("QUAL|{phase}|{facts}");
}

/// (path, sha256, ownership) of every manifest file, from the manifest JSON itself.
fn files_of(r: &FixtureRelease) -> Vec<(String, String, String)> {
    let v: serde_json::Value = serde_json::from_slice(&r.manifest_json).unwrap();
    v["files"]
        .as_array()
        .unwrap()
        .iter()
        .map(|f| {
            (
                f["path"].as_str().unwrap().to_owned(),
                f["sha256"].as_str().unwrap().to_owned(),
                f["ownership"].as_str().unwrap().to_owned(),
            )
        })
        .collect()
}

fn hex_of_file(p: &Path) -> String {
    use std::io::Read;
    use sha2::{Digest, Sha256};
    let mut f = fs::File::open(p).unwrap();
    let mut h = Sha256::new();
    let mut buf = vec![0u8; 1 << 20];
    loop {
        let n = f.read(&mut buf).unwrap();
        if n == 0 {
            break;
        }
        h.update(&buf[..n]);
    }
    h.finalize().iter().map(|b| format!("{b:02x}")).collect()
}

/// Every file of `r` is on disk with its manifest hash; returns the count. Files the player owns are not compared.
fn assert_matches_inventory(root: &Path, r: &FixtureRelease, skip: &BTreeSet<String>) -> usize {
    let mut n = 0;
    for (path, sha, _) in files_of(r) {
        if skip.contains(&path) {
            continue;
        }
        let p = root.join(&path);
        assert!(p.is_file(), "missing {path}");
        assert_eq!(hex_of_file(&p), sha, "{path} differs from the approved inventory");
        n += 1;
    }
    n
}

/// Every file under `root` as a relative path (the sentinel and launcher bookkeeping excluded by the caller).
fn walk(root: &Path) -> BTreeSet<String> {
    fn go(dir: &Path, prefix: &str, out: &mut BTreeSet<String>) {
        for e in fs::read_dir(dir).unwrap() {
            let e = e.unwrap();
            let name = e.file_name().into_string().unwrap();
            let rel = if prefix.is_empty() { name } else { format!("{prefix}/{name}") };
            if e.file_type().unwrap().is_dir() {
                go(&e.path(), &rel, out);
            } else {
                out.insert(rel);
            }
        }
    }
    let mut out = BTreeSet::new();
    go(root, "", &mut out);
    out
}

fn new_pack_names(dir: &Path, r: &FixtureRelease) -> Vec<String> {
    let mut v: Vec<String> = fs::read_dir(dir)
        .unwrap()
        .map(|e| e.unwrap().file_name().into_string().unwrap())
        .filter(|n| n.starts_with("pack-") && n.ends_with(".7z"))
        .collect();
    v.retain(|n| r.manifest.packs.iter().any(|p| p.archive.url.ends_with(n.as_str())));
    v.sort();
    v
}

fn sorted(mut v: Vec<String>) -> Vec<String> {
    v.sort();
    v
}

#[test]
fn pd2rx_cathedral_release_in_a_disposable_install() {
    let (d1, d2, d3) = (env_dir("QUAL_R1"), env_dir("QUAL_R2"), env_dir("QUAL_R3"));
    let rig = Rig::new();
    for d in [&d1, &d2, &d3] {
        rig.serve(d);
    }
    let r1 = rig.release(&d1);
    let r2 = rig.release(&d2);
    let r3 = rig.release(&d3);
    assert_eq!(r1.manifest.packs.len(), 59);
    let root = rig.game.product_root(&r1);

    // ---- save-breaking acknowledgement is enforced
    let mut refuse = rig.request(Install, &r1, None);
    refuse.acknowledge_save_breaking = false;
    let (res, hits) = rig.run(&refuse);
    let err = res.expect_err("an unacknowledged save-breaking install must be refused");
    assert_eq!(err.code, ErrorCode::SaveBreakingNotAcknowledged);
    assert!(hits.is_empty());
    said("save-breaking-ack", format!("refused {:?}, 0 packs fetched, nothing installed", err.code));

    // ---- full install: every file against the manifest's SHA-256
    let (res, hits) = rig.run(&rig.request(Install, &r1, None));
    res.unwrap();
    assert_eq!(hits.len(), 59, "every pack once");
    assert_eq!(sorted(hits.clone()).len(), hits.iter().collect::<BTreeSet<_>>().len());
    let n = assert_matches_inventory(&root, &r1, &BTreeSet::new());
    assert_eq!(rig.installed_release().as_deref(), Some(r1.release_id()));
    said("full-install", format!("packs={} files_hashed={n} release={}", hits.len(), r1.release_id()));

    // ---- player protection: edit a shipped default, add saves and unknown files, leave another default untouched
    let edited_path = "d2rloader/config/loot-filter.toml";
    let untouched_path = "d2rloader/config/filter/pd2r-starter.json";
    let mut edited = fs::read(root.join(edited_path)).unwrap();
    edited.extend_from_slice(b"\n# player edit\n");
    fs::write(root.join(edited_path), &edited).unwrap();
    let save = root.join("save/Hero.d2s");
    fs::create_dir_all(save.parent().unwrap()).unwrap();
    fs::write(&save, b"qualification save").unwrap();
    let unknown = root.join("player-notes/notes.txt");
    fs::create_dir_all(unknown.parent().unwrap()).unwrap();
    fs::write(&unknown, b"unknown file").unwrap();
    let skip: BTreeSet<String> = [edited_path.to_owned()].into();

    // ---- required-setting conflict: the player's d2rloader.toml says another save mode
    let toml_path = root.join("d2rloader/config/d2rloader.toml");
    let original_toml = fs::read(&toml_path).unwrap();
    fs::write(&toml_path, b"[d2rcore.save_format]\nmode = \"legacy\"\n").unwrap();
    let next = r2_as_next(&rig, &r1, "0.9.0-conflict");
    let (res, hits) = rig.run(&rig.request(Update, &next, Some(&r1.manifest)));
    let err = res.expect_err("a conflicting required setting must stop the update");
    assert_eq!(err.code, ErrorCode::MandatorySettingConflict);
    assert!(hits.is_empty());
    assert_eq!(fs::read(&toml_path).unwrap(), b"[d2rcore.save_format]\nmode = \"legacy\"\n");
    assert_eq!(rig.installed_release().as_deref(), Some(r1.release_id()));
    said("required-setting-conflict", format!("refused {:?}, player file untouched, install unchanged", err.code));
    fs::write(&toml_path, &original_toml).unwrap();

    // ---- unchanged update with a distinct release id: zero packs
    let same = r2_as_next(&rig, &r1, "0.9.0-same");
    let (res, hits) = rig.run(&rig.request(Update, &same, Some(&r1.manifest)));
    res.unwrap();
    assert!(hits.is_empty(), "an unchanged update fetched {hits:?}");
    assert_eq!(rig.installed_release().as_deref(), Some(same.release_id()));
    assert_eq!(fs::read(root.join(edited_path)).unwrap(), edited);
    said("unchanged-update", format!("release {} -> {}, packs fetched=0", r1.release_id(), same.release_id()));

    // ---- selective update: the real next release, only its new packs
    let want = sorted(new_pack_names(&d2, &r2));
    let (res, hits) = rig.run(&rig.request(Update, &r2, Some(&same.manifest)));
    res.unwrap();
    assert_eq!(sorted(hits.clone()), want, "the update fetched other packs than the release's new ones");
    let n = assert_matches_inventory(&root, &r2, &skip);
    assert_eq!(rig.installed_release().as_deref(), Some(r2.release_id()));
    said("selective-update", format!("release={} fetched={:?} files_hashed={n}", r2.release_id(), hits));

    // ---- player protection after the update
    assert_eq!(fs::read(root.join(edited_path)).unwrap(), edited, "an edited default was replaced");
    assert_eq!(fs::read(&save).unwrap(), b"qualification save");
    assert_eq!(fs::read(&unknown).unwrap(), b"unknown file");
    said("player-protection", "edited loot-filter.toml kept, save and unknown file kept".into());

    // ---- a release that changes shipped defaults: an untouched default upgrades, an edited one stays
    let before_sha = hex_of_file(&root.join(untouched_path));
    let r3_sha = files_of(&r3).into_iter().find(|f| f.0 == untouched_path).unwrap().1;
    assert_ne!(before_sha, r3_sha, "R3 must change {untouched_path}");
    let (res, hits) = rig.run(&rig.request(Update, &r3, Some(&r2.manifest)));
    res.unwrap();
    assert_eq!(sorted(hits.clone()), sorted(new_pack_names(&d3, &r3)));
    assert_eq!(hex_of_file(&root.join(untouched_path)), r3_sha, "an untouched default did not upgrade");
    assert_eq!(fs::read(root.join(edited_path)).unwrap(), edited, "an edited default was replaced");
    assert_eq!(fs::read(&save).unwrap(), b"qualification save");
    assert_eq!(fs::read(&unknown).unwrap(), b"unknown file");
    let n = assert_matches_inventory(&root, &r3, &skip);
    said("defaults-update", format!("release={} fetched={:?}; untouched {untouched_path} upgraded {}.. -> {}..; edited {edited_path} kept; files_hashed={n}", r3.release_id(), hits, &before_sha[..12], &r3_sha[..12]));

    // ---- repair after damage: a deleted Cathedral file, a corrupted core file and a truncated plugin
    let files = files_of(&r3);
    let pick = |needle: &str| files.iter().find(|f| f.0.contains(needle) && f.2 == "managed").unwrap().0.clone();
    let cathedral = pick("mc12d6/flame0.sprite");
    let core = pick("data/global/excel/skills.txt");
    let plugin = pick("d2rloader/plugins/core-rules.dll");
    fs::remove_file(root.join(&cathedral)).unwrap();
    fs::write(root.join(&core), b"damaged").unwrap();
    let dll = fs::read(root.join(&plugin)).unwrap();
    fs::write(root.join(&plugin), &dll[..dll.len() / 2]).unwrap();
    let (res, hits) = rig.run(&rig.request(Repair, &r3, Some(&r3.manifest)));
    res.unwrap();
    let n = assert_matches_inventory(&root, &r3, &skip);
    assert_eq!(fs::read(&save).unwrap(), b"qualification save");
    assert_eq!(fs::read(&unknown).unwrap(), b"unknown file");
    assert_eq!(fs::read(root.join(edited_path)).unwrap(), edited);
    said("repair", format!("damaged {cathedral}, {core}, {plugin}; fetched={:?}; files_hashed={n}", hits));

    // ---- interrupted operation and recovery: a repair crashes during activation, rolls back, the retry completes
    fs::remove_file(root.join(&cathedral)).unwrap();
    let before = walk(&root);
    let crash = FailAt { boundary: Boundary::StagedMovedToLive, point: FaultPoint::AfterEntry(0) };
    let upd = rig.request(Repair, &r3, Some(&r3.manifest));
    let (res, first) = rig.run_with(&crash, &upd);
    assert!(res.is_err());
    let recovered = ops::recover(&rig.env(&NoFaults), rig.game.d2r(), &r3.manifest).unwrap();
    assert_eq!(recovered, Recovery::RolledBack);
    assert_eq!(rig.installed_release().as_deref(), Some(r3.release_id()));
    assert_eq!(walk(&root), before, "the tree changed by a rolled-back crash");
    let (res, hits) = rig.run(&upd);
    res.unwrap();
    assert_matches_inventory(&root, &r3, &skip);
    assert_eq!(fs::read(&save).unwrap(), b"qualification save");
    said("interrupted", format!("repair crashed at StagedMovedToLive after fetching {first:?} -> {recovered:?}, tree identical to before; retry fetched {hits:?} and restored the inventory"));
}

/// A clean install over a manual install: the files a player copied by hand are replaced by the approved ones, a
/// consent is required first, and what the release does not own survives.
#[test]
fn pd2rx_clean_install_over_a_manual_install() {
    let d1 = env_dir("QUAL_R1");
    // The "manual install" is the release's own d2rloader/ tree (a copy made with a file manager) with a truncated
    // plugin and a hand-edited default, in a second disposable game that the launcher has never touched.
    let src = Rig::new();
    src.serve(&d1);
    let r1 = src.release(&d1);
    let src_root = src.game.product_root(&r1);
    let (res, _) = src.run(&src.request(Install, &r1, None));
    res.unwrap();

    let rig2 = Rig::new();
    rig2.serve(&d1);
    let m1 = rig2.release(&d1);
    let root2 = rig2.game.product_root(&m1);
    let manual: Vec<_> = files_of(&r1).into_iter().filter(|f| f.0.starts_with("d2rloader/")).collect();
    for (path, _, _) in &manual {
        let dst = root2.join(path);
        fs::create_dir_all(dst.parent().unwrap()).unwrap();
        fs::copy(src_root.join(path), &dst).unwrap();
    }
    let plugin = "d2rloader/plugins/core-rules.dll";
    let dll = fs::read(root2.join(plugin)).unwrap();
    fs::write(root2.join(plugin), &dll[..dll.len() / 2]).unwrap();
    let default = "d2rloader/config/filter/pd2r-starter.json";
    let mut hand_edited = fs::read(root2.join(default)).unwrap();
    hand_edited.extend_from_slice(b"\n");
    fs::write(root2.join(default), &hand_edited).unwrap();
    fs::write(root2.join("player-notes.txt"), b"manual install extra").unwrap();

    let refused = {
        let mut c = rig2.request(CleanInstall, &m1, None);
        c.consent_clean_install = false;
        rig2.run(&c).0.expect_err("clean install without consent")
    };
    assert_eq!(refused.code, ErrorCode::CleanInstallConsentRequired);
    assert_eq!(fs::read(root2.join("player-notes.txt")).unwrap(), b"manual install extra");
    let mut clean = rig2.request(CleanInstall, &m1, None);
    clean.consent_clean_install = true;
    let (res, hits) = rig2.run(&clean);
    res.unwrap();
    let kept = fs::read(root2.join(default)).unwrap() == hand_edited;
    let skip: BTreeSet<String> = if kept { [default.to_owned()].into() } else { BTreeSet::new() };
    let n = assert_matches_inventory(&root2, &m1, &skip);
    said(
        "clean-install-over-manual",
        format!(
            "{} manual files pre-placed (plugin truncated, default hand-edited); consent required first; packs fetched={}; files_hashed={n}; truncated plugin replaced; hand-edited default {}; foreign file kept={}",
            manual.len(),
            hits.len(),
            if kept { "kept" } else { "replaced" },
            root2.join("player-notes.txt").is_file()
        ),
    );
}

/// A copy of `r` with a distinct release id (an unchanged release): same files, same packs.
fn r2_as_next(rig: &Rig, r: &FixtureRelease, version: &str) -> FixtureRelease {
    let mut data: serde_json::Value = serde_json::from_slice(&r.manifest_json).unwrap();
    data["display_version"] = serde_json::json!(version);
    data["release_id"] = serde_json::json!(format!("pd2rx-{version}"));
    let manifest_json = serde_json::to_vec(&data).unwrap();
    let mut manifest = ReleaseManifest::parse(&manifest_json).unwrap();
    for (p, local) in manifest.packs.iter_mut().zip(&r.manifest.packs) {
        p.archive.url = local.archive.url.clone();
    }
    let _ = rig;
    FixtureRelease { manifest, manifest_json, archive: vec![], packs: vec![], payload: BTreeMap::new() }
}
