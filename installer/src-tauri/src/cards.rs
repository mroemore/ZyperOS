// The cards in this computer, and what is on each.
//
// A card is a whole disk that is removable media: an SD card in a reader, or
// a flash drive. Fixed disks are never offered, external ones included, so a
// backup drive can't be picked by mistake. On a Mac that means asking for
// "removable media", not "external": the built-in SD reader calls itself
// internal, and a listing of external disks misses the card in it. And the
// disk the computer runs from is never offered, removable or not: a Mac or a
// PC can start from a USB drive, a Linux live stick is removable media.
//
// What is on a card decides what the installer offers. A card with ZyperOS's
// own system on it is known by its boot partition: PX2BOOT on the GKD Pixel
// 2's, BRICKBOOT on the Brick's. Its games partition is ZYPEROS, made by its
// first start (TORTOS on a card from before ZyperOS, which updates in place).
// ZyperOS/VERSION there says which ZyperOS (TortOS/VERSION, which TortOS).

use serde::Serialize;
use std::fs;
use std::path::Path;

#[derive(Serialize, Clone, Copy, Debug, PartialEq)]
#[serde(rename_all = "lowercase")]
pub enum Device {
    Brick,
    Pixel2,
    /// The TrimUI Smart Pro, which runs the Brick's system: its card is the
    /// Brick's layout, with the same closed files
    SmartPro,
    /// The R36S, on the Pixel 2's system and card layout with its own boot
    /// partition (plastron's board/r36s): a test device, offered as the
    /// Smart Pro is, only for an image file that is for it, until a release
    /// carries its image (config/devices). Its board's panel is picked on
    /// the page (r36s.rs)
    R36s,
}

impl Device {
    /// Every device this installer knows, in the order the page shows them
    pub const ALL: [Device; 4] = [Device::Pixel2, Device::Brick, Device::SmartPro, Device::R36s];

    /// Its id, as ZyperOS names it (config/devices, the release's
    /// ZyperOS-v<version>-<id>.img.xz, the page's data-value)
    pub fn id(self) -> &'static str {
        match self {
            Device::Pixel2 => "pixel2",
            Device::Brick => "brick",
            Device::SmartPro => "smartpro",
            Device::R36s => "r36s",
        }
    }

    /// A handheld on the Brick's system (ZyperOS's plastron board/brick): its
    /// card is the Brick's layout, its closed files the Brick's, and its
    /// update the Brick's
    pub fn on_brick_system(self) -> bool {
        matches!(self, Device::Brick | Device::SmartPro)
    }

    pub fn from_id(id: &str) -> Option<Device> {
        Device::ALL.into_iter().find(|d| d.id() == id)
    }
}

#[derive(Serialize, Clone, Debug)]
pub struct Card {
    /// How this system names the disk: disk4 on a Mac, /dev/sdb on Linux,
    /// \\.\PhysicalDrive2 on Windows
    pub id: String,
    /// The volume's label where there is one, else the reader's name
    pub name: String,
    pub size_bytes: u64,
    /// The reader or drive, as the system names it
    pub reader: String,
    /// Which device's system is on it, if any
    pub device: Option<Device>,
    /// "ZyperOS", or "TortOS" for a card from before ZyperOS: whose folder
    /// the games partition has. None until the games partition can be read
    pub os: Option<String>,
    /// The version from ZyperOS/VERSION (or TortOS/VERSION)
    pub version: Option<String>,
    pub games: u32,
    pub songs: u32,
    pub books: u32,
    /// Where its games partition is mounted, if it is
    pub volume: Option<String>,
    /// Read-only media: an SD card with its lock switch down
    pub locked: bool,
    /// False for a card with ZyperOS's own system that has never been
    /// started: its games partition is made by its first start, and until
    /// then there is no ZyperOS/ and no version to read
    pub started: bool,
    /// The player's PICO-8 in Bios/PICO-8 on its games partition: its
    /// version, "" when its version.txt doesn't say (put there by hand), None
    /// when there is none (pico8.rs)
    pub pico8: Option<String>,
}

/// The device whose system a boot partition's label names: PX2BOOT the GKD
/// Pixel 2's, BRICKBOOT the Brick's, SMARTBOOT the Smart Pro's, R36SBOOT the
/// R36S's. None for any other label.
pub fn system_of(label: &str) -> Option<Device> {
    match label {
        "PX2BOOT" => Some(Device::Pixel2),
        "BRICKBOOT" => Some(Device::Brick),
        "SMARTBOOT" => Some(Device::SmartPro),
        "R36SBOOT" => Some(Device::R36s),
        _ => None,
    }
}

/// The games partition's label: ZYPEROS, or TORTOS on a card made before
/// ZyperOS
fn is_games(label: &str) -> bool {
    matches!(label, "ZYPEROS" | "TORTOS")
}

const AUDIO: &[&str] = &["mp3", "m4a", "m4b", "aac", "flac", "ogg", "opus", "wav"];

fn visible(name: &str) -> bool {
    !name.starts_with('.')
}

fn entries(dir: &Path) -> Vec<fs::DirEntry> {
    fs::read_dir(dir)
        .map(|it| {
            it.flatten()
                .filter(|e| visible(&e.file_name().to_string_lossy()))
                .collect()
        })
        .unwrap_or_default()
}

/// Games: each file or folder in a console's folder under Roms/, as a game
/// with several discs keeps them in a folder of its own.
fn count_games(root: &Path) -> u32 {
    entries(&root.join("Roms"))
        .iter()
        .filter(|console| console.path().is_dir())
        .map(|console| entries(&console.path()).len() as u32)
        .sum()
}

/// Songs: every audio file anywhere under Music/.
fn count_songs(dir: &Path) -> u32 {
    entries(dir)
        .iter()
        .map(|e| {
            let p = e.path();
            if p.is_dir() {
                count_songs(&p)
            } else {
                let ext = p.extension().map(|x| x.to_string_lossy().to_lowercase());
                u32::from(ext.is_some_and(|x| AUDIO.contains(&x.as_str())))
            }
        })
        .sum()
}

/// Audiobooks: each folder or audio file straight in Audiobooks/ is one book,
/// however many chapter files it holds.
fn count_books(root: &Path) -> u32 {
    entries(&root.join("Audiobooks"))
        .iter()
        .filter(|e| {
            let p = e.path();
            p.is_dir()
                || p.extension()
                    .map(|x| x.to_string_lossy().to_lowercase())
                    .is_some_and(|x| AUDIO.contains(&x.as_str()))
        })
        .count() as u32
}

fn read_version(folder: &Path) -> Option<String> {
    let v = fs::read_to_string(folder.join("VERSION")).ok()?;
    let v = v.trim();
    (!v.is_empty()).then(|| v.to_string())
}

/// Fills in what a mounted volume holds. `system` is the device whose boot
/// partition the disk carries, if any (system_of).
fn read_contents(card: &mut Card, root: &Path, system: Option<Device>) {
    card.volume = Some(root.to_string_lossy().into_owned());
    card.device = system;
    for os in ["ZyperOS", "TortOS"] {
        let folder = root.join(os);
        if system.is_some() && folder.is_dir() {
            card.os = Some(os.to_string());
            card.version = read_version(&folder);
            break;
        }
    }
    card.games = count_games(root);
    card.songs = count_songs(&root.join("Music"));
    card.books = count_books(root);
    card.pico8 = system.and_then(|_| crate::pico8::on_card(root));
}

#[cfg(target_os = "macos")]
mod system {
    use super::*;
    use plist::Value;
    use std::process::Command;

    fn diskutil(args: &[&str]) -> Option<Value> {
        let out = Command::new("diskutil").args(args).output().ok()?;
        if !out.status.success() {
            return None;
        }
        Value::from_reader_xml(&out.stdout[..]).ok()
    }

    fn text(d: &plist::Dictionary, key: &str) -> String {
        d.get(key).and_then(Value::as_string).unwrap_or("").to_string()
    }

    fn flag(d: &plist::Dictionary, key: &str) -> bool {
        d.get(key).and_then(Value::as_boolean).unwrap_or(false)
    }

    /// The whole disk a disk or partition identifier is on: disk0 for
    /// disk0s2
    pub(crate) fn whole(id: &str) -> String {
        let digits = id.strip_prefix("disk").map_or(0, |r| r.bytes().take_while(u8::is_ascii_digit).count());
        id[..("disk".len() + digits).min(id.len())].to_string()
    }

    /// The disks the running system is on: the whole disk under the volume
    /// at /, and for APFS the physical stores of its container, which is how
    /// a Mac started from an external drive names that drive.
    fn system_disks() -> Vec<String> {
        let Some(root) = diskutil(&["info", "-plist", "/"]) else { return Vec::new() };
        let Some(root) = root.as_dictionary() else { return Vec::new() };
        let mut disks = vec![whole(&text(root, "ParentWholeDisk"))];
        for store in root.get("APFSPhysicalStores").and_then(Value::as_array).into_iter().flatten() {
            if let Some(s) = store.as_dictionary() {
                disks.push(whole(&text(s, "APFSPhysicalStore")));
            }
        }
        disks.retain(|d| d.len() > "disk".len());
        disks
    }

    pub fn list() -> Vec<Card> {
        let Some(all) = diskutil(&["list", "-plist"]) else { return Vec::new() };
        // Asked first: without an answer, no disk is offered at all
        let system = system_disks();
        if system.is_empty() {
            return Vec::new();
        }
        let Some(disks) = all
            .as_dictionary()
            .and_then(|d| d.get("AllDisksAndPartitions"))
            .and_then(Value::as_array)
        else {
            return Vec::new();
        };
        let mut cards = Vec::new();
        for disk in disks.iter().filter_map(Value::as_dictionary) {
            let id = text(disk, "DeviceIdentifier");
            if system.contains(&id) {
                continue;
            }
            let Some(info) = diskutil(&["info", "-plist", &id]) else { continue };
            let Some(info) = info.as_dictionary() else { continue };
            // A card: removable media, a real device, not a disk image
            if !flag(info, "RemovableMedia")
                || text(info, "VirtualOrPhysical") == "Virtual"
                || text(info, "BusProtocol") == "Disk Image"
            {
                continue;
            }
            let partitions: Vec<&plist::Dictionary> = disk
                .get("Partitions")
                .and_then(Value::as_array)
                .map(|a| a.iter().filter_map(Value::as_dictionary).collect())
                .unwrap_or_default();
            let system = partitions.iter().find_map(|p| system_of(&text(p, "VolumeName")));
            let started = system.is_none() || partitions.iter().any(|p| is_games(&text(p, "VolumeName")));
            let size = info.get("TotalSize").and_then(Value::as_unsigned_integer).unwrap_or(0);
            let mut card = Card {
                id: id.clone(),
                name: text(info, "MediaName"),
                size_bytes: size,
                reader: text(info, "MediaName"),
                // An SD card's lock switch, down
                locked: info.get("WritableMedia").and_then(Value::as_boolean) == Some(false),
                device: None,
                os: None,
                version: None,
                games: 0,
                songs: 0,
                books: 0,
                volume: None,
                started,
                pico8: None,
            };
            // Where the games are: ZYPEROS on a card with ZyperOS's own system
            // (on a Brick card not started yet the largest is its root), else
            // the largest partition
            let main = if system.is_some() {
                partitions.iter().find(|p| is_games(&text(p, "VolumeName")))
            } else {
                partitions
                    .iter()
                    .max_by_key(|p| p.get("Size").and_then(Value::as_unsigned_integer).unwrap_or(0))
            };
            if let Some(name) = main.map(|p| text(p, "VolumeName")).filter(|n| !n.is_empty()) {
                card.name = name;
            }
            match main.map(|p| text(p, "MountPoint")).filter(|m| !m.is_empty()) {
                Some(m) => read_contents(&mut card, Path::new(&m), system),
                None => card.device = system,
            }
            cards.push(card);
        }
        cards
    }
}

/// Linux: lsblk, which every distribution has, for disks and their
/// partitions' labels and mount points. A card shows as the Pixel 2's or the
/// Brick's from its boot partition's label even before the desktop mounts it;
/// what is on it can only be read once it is mounted. A desktop mounts a
/// card's partitions by itself, or only once one is clicked (Ubuntu 26.04's
/// live session, 2026-10-24): a card's FAT and exFAT partitions not mounted
/// are mounted here, once each time it goes in, through udisks, as the desktop
/// would, without a password, tried again over the next polls while one is
/// still not mounted (right after a card goes in, lsblk can know a partition a
/// moment before udisks does, and the first try fails). The installer reads
/// what is on a card through them, and a move and a restore copy files through
/// them.
#[cfg(target_os = "linux")]
mod system {
    use super::*;
    use serde_json::Value;
    use std::process::Command;

    pub(super) fn lsblk() -> Option<String> {
        let out = Command::new("lsblk")
            .args(["-J", "-b", "-o", "NAME,PATH,SIZE,RM,HOTPLUG,RO,TYPE,MODEL,LABEL,FSTYPE,MOUNTPOINT"])
            .output()
            .ok()?;
        out.status.success().then(|| String::from_utf8_lossy(&out.stdout).into_owned())
    }

    /// How many polls have tried to mount a card's partitions since it went
    /// in, up to TRIES: a card taken out comes off it
    static MOUNTED: std::sync::Mutex<Vec<(String, u32)>> = std::sync::Mutex::new(Vec::new());
    const TRIES: u32 = 5;

    pub fn list() -> Vec<Card> {
        let Some(mut json) = lsblk() else { return Vec::new() };
        let cards = parse(&json);
        let mut mounted = MOUNTED.lock().unwrap();
        mounted.retain(|(d, _)| cards.iter().any(|c| &c.id == d));
        let mut tried = Vec::new();
        for (disk, part) in unmounted(&json) {
            let n = mounted.iter().find(|(d, _)| *d == disk).map_or(0, |(_, n)| *n);
            if n >= TRIES {
                continue;
            }
            let _ = Command::new("udisksctl").args(["mount", "-b", &part, "--no-user-interaction"]).output();
            if !tried.contains(&disk) {
                tried.push(disk);
            }
        }
        for disk in &tried {
            match mounted.iter_mut().find(|(d, _)| d == disk) {
                Some((_, n)) => *n += 1,
                None => mounted.push((disk.clone(), 1)),
            }
        }
        let tried = !tried.is_empty();
        if tried {
            json = lsblk().unwrap_or(json);
        }
        parse(&json)
    }

    /// The FAT and exFAT partitions of the cards parse lists that have no
    /// mount point: (the card, the partition)
    pub(super) fn unmounted(json: &str) -> Vec<(String, String)> {
        let Ok(root) = serde_json::from_str::<Value>(json) else { return Vec::new() };
        let ids: Vec<String> = parse(json).into_iter().map(|c| c.id).collect();
        let mut out = Vec::new();
        for d in root.get("blockdevices").and_then(Value::as_array).into_iter().flatten() {
            let path = text(d, "path");
            if !ids.iter().any(|i| i == path) {
                continue;
            }
            for p in d.get("children").and_then(Value::as_array).into_iter().flatten() {
                if text(p, "mountpoint").is_empty() && matches!(text(p, "fstype"), "vfat" | "exfat") {
                    out.push((path.to_string(), text(p, "path").to_string()));
                }
            }
        }
        out
    }

    // lsblk's JSON changed over the years: flags and sizes were strings
    // ("1", "64021856256") before util-linux 2.33 and are true and numbers since
    fn truthy(v: Option<&Value>) -> bool {
        match v {
            Some(Value::Bool(b)) => *b,
            Some(Value::String(s)) => s == "1",
            Some(Value::Number(n)) => n.as_u64() == Some(1),
            _ => false,
        }
    }

    fn number(v: Option<&Value>) -> u64 {
        match v {
            Some(Value::Number(n)) => n.as_u64().unwrap_or(0),
            Some(Value::String(s)) => s.parse().unwrap_or(0),
            _ => 0,
        }
    }

    fn text<'a>(v: &'a Value, key: &str) -> &'a str {
        v.get(key).and_then(Value::as_str).unwrap_or("").trim()
    }

    /// The running system's own disk is never a card: on a Raspberry Pi it is
    /// an SD card too, and a live USB stick's (Ubuntu's, 2026-10-24) is
    /// removable and mounted at /cdrom and under /var. A disk with any
    /// partition mounted outside where desktops put removable drives is the
    /// system's.
    fn holds_the_system(parts: &[Value]) -> bool {
        parts.iter().any(|p| {
            let m = text(p, "mountpoint");
            !m.is_empty() && !["/media/", "/run/media/", "/mnt/"].iter().any(|r| m.starts_with(r))
        })
    }

    pub(super) fn parse(json: &str) -> Vec<Card> {
        let Ok(root) = serde_json::from_str::<Value>(json) else { return Vec::new() };
        let Some(devices) = root.get("blockdevices").and_then(Value::as_array) else {
            return Vec::new();
        };
        let mut cards = Vec::new();
        for d in devices {
            let name = text(d, "name");
            let removable = truthy(d.get("rm")) || truthy(d.get("hotplug")) || name.starts_with("mmcblk");
            let size = number(d.get("size"));
            if text(d, "type") != "disk" || !removable || size == 0 {
                continue;
            }
            let parts: Vec<Value> = d.get("children").and_then(Value::as_array).cloned().unwrap_or_default();
            if holds_the_system(&parts) {
                continue;
            }
            let system = parts.iter().find_map(|p| system_of(text(p, "label")));
            let started = system.is_none() || parts.iter().any(|p| is_games(text(p, "label")));
            let model = text(d, "model");
            let mut card = Card {
                id: text(d, "path").to_string(),
                name: if model.is_empty() { name.to_string() } else { model.to_string() },
                size_bytes: size,
                reader: model.to_string(),
                locked: truthy(d.get("ro")),
                device: None,
                os: None,
                version: None,
                games: 0,
                songs: 0,
                books: 0,
                volume: None,
                started,
                pico8: None,
            };
            // Where the games are: ZYPEROS on a card with ZyperOS's own system,
            // never its root, which a desktop may mount too (and whose label,
            // rootfs, once named the card); else the largest partition
            let main = if system.is_some() {
                parts.iter().find(|p| is_games(text(p, "label")))
            } else {
                parts.iter().max_by_key(|p| number(p.get("size")))
            };
            if let Some(l) = main.map(|p| text(p, "label")).filter(|l| !l.is_empty()) {
                card.name = l.to_string();
            }
            match main.map(|p| text(p, "mountpoint")).filter(|m| !m.is_empty()) {
                Some(m) => read_contents(&mut card, Path::new(m), system),
                None => card.device = system,
            }
            cards.push(card);
        }
        cards
    }
}

/// Windows: the disks whose media is removable (a card in a reader; never a
/// hard drive, internal or external), each with the drive letters on it, so a
/// card with ZyperOS's own system (PX2BOOT or BRICKBOOT, and ZYPEROS) shows once.
/// The disk Windows runs from is never offered, removable or not (Windows To
/// Go, a PC started from a USB drive).
/// By disk, not by letter: Windows doesn't always mount a card's partitions
/// (seen 2026-10-24, on a machine where it had before), and a blank card, or
/// one an interrupted install left without a table, has no readable volume at
/// all. Either way the card is still listed. A card whose data partitions have
/// no letters gets them, tried over the first polls after it goes in, as
/// Windows would have given them: the installer reads what is on a card through its letters.
#[cfg(windows)]
mod system {
    use super::*;
    use std::collections::BTreeMap;
    use windows::core::PCWSTR;
    use windows::Win32::Foundation::{CloseHandle, HANDLE};
    use windows::Win32::Storage::FileSystem::{
        CreateFileW, GetLogicalDrives, GetVolumeInformationW, FILE_FLAGS_AND_ATTRIBUTES,
        FILE_SHARE_READ, FILE_SHARE_WRITE, OPEN_EXISTING,
    };
    use windows::Win32::System::Ioctl::{IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, IOCTL_STORAGE_GET_DEVICE_NUMBER};
    use windows::Win32::System::IO::DeviceIoControl;

    /// CTL_CODE(IOCTL_STORAGE_BASE 0x2d, 0x500, METHOD_BUFFERED,
    /// FILE_ANY_ACCESS): winioctl.h's value
    const IOCTL_STORAGE_QUERY_PROPERTY: u32 = 0x002D_1400;

    fn wide(s: &str) -> Vec<u16> {
        s.encode_utf16().chain(Some(0)).collect()
    }

    /// Opened with no access at all: enough to ask questions, never to write.
    fn open(path: &str) -> Option<HANDLE> {
        let w = wide(path);
        unsafe {
            CreateFileW(PCWSTR(w.as_ptr()), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING,
                        FILE_FLAGS_AND_ATTRIBUTES(0), None)
        }
        .ok()
    }

    fn disk_number(letter: char) -> Option<u32> {
        let h = open(&format!("\\\\.\\{letter}:"))?;
        // STORAGE_DEVICE_NUMBER: type, number, partition
        let mut out = [0u32; 3];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, None, 0, Some(out.as_mut_ptr() as *mut _),
                            std::mem::size_of_val(&out) as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        ok.then_some(out[1])
    }

    /// The disk's size, 0 when there is no medium. The geometry request, as
    /// it needs no access to the disk: asking for its length needs read
    /// access, which takes an administrator, and quietly gave 0 without one
    /// (2026-10-07). An empty slot in a reader refuses it, or says 0.
    fn disk_size(disk: u32) -> u64 {
        let Some(h) = open(&format!("\\\\.\\PhysicalDrive{disk}")) else { return 0 };
        // DISK_GEOMETRY_EX: a 24-byte DISK_GEOMETRY, then the size; u64s for
        // the alignment, and room for the partition and detection data after
        let mut out = [0u64; 32];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, None, 0, Some(out.as_mut_ptr() as *mut _),
                            std::mem::size_of_val(&out) as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        if ok && n >= 32 { out[3] } else { 0 }
    }

    /// The volume's label, or None when there is no volume to read: an empty
    /// card reader slot.
    fn label(letter: char) -> Option<String> {
        let root = wide(&format!("{letter}:\\"));
        let mut name = [0u16; 261];
        unsafe { GetVolumeInformationW(PCWSTR(root.as_ptr()), Some(&mut name), None, None, None, None) }.ok()?;
        let len = name.iter().position(|&c| c == 0).unwrap_or(name.len());
        Some(String::from_utf16_lossy(&name[..len]))
    }

    /// Whether the disk's media is removable, and the reader's name, from
    /// STORAGE_DEVICE_DESCRIPTOR: RemovableMedia at byte 10, the product's
    /// offset at 16. A card reader says removable; a USB hard drive doesn't.
    fn describe(disk: u32) -> Option<(bool, String)> {
        let h = open(&format!("\\\\.\\PhysicalDrive{disk}"))?;
        // STORAGE_PROPERTY_QUERY: StorageDeviceProperty, PropertyStandardQuery
        let query = [0u8; 12];
        let mut out = [0u8; 1024];
        let mut n = 0u32;
        let ok = unsafe {
            DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, Some(query.as_ptr().cast()), 12,
                            Some(out.as_mut_ptr().cast()), out.len() as u32, Some(&mut n), None)
        }
        .is_ok();
        unsafe { let _ = CloseHandle(h); }
        if !ok || n < 36 {
            return None;
        }
        let at = u32::from_le_bytes(out[16..20].try_into().unwrap()) as usize;
        let product = match out.get(at..n as usize) {
            Some(rest) if at > 0 => {
                let end = rest.iter().position(|&b| b == 0).unwrap_or(rest.len());
                String::from_utf8_lossy(&rest[..end]).trim().to_string()
            }
            _ => String::new(),
        };
        Some((out[10] != 0, product))
    }

    /// How many polls have given letters to a disk's partitions since its card
    /// went in, up to TRIES: a disk with no card, or gone, comes off it
    static MOUNTED: std::sync::Mutex<Vec<(u32, u32)>> = std::sync::Mutex::new(Vec::new());
    const TRIES: u32 = 3;

    /// Letters for the card's data partitions that have none, through
    /// Windows' own storage commands (what Disk Management does): FAT and
    /// exFAT ones, never the Linux system partitions.
    fn mount_unlettered(disk: u32) {
        use std::os::windows::process::CommandExt;
        const CREATE_NO_WINDOW: u32 = 0x0800_0000;
        let script = format!(
            "Get-Partition -DiskNumber {disk} | Where-Object {{ -not $_.DriveLetter -and \
             $_.Type -match 'Basic|IFS|FAT' }} | Add-PartitionAccessPath -AssignDriveLetter"
        );
        let _ = std::process::Command::new("powershell")
            .args(["-NoProfile", "-NonInteractive", "-Command", &script])
            .creation_flags(CREATE_NO_WINDOW)
            .output();
    }

    /// Every drive letter, by the disk it is on, with its label: None for a
    /// letter with no readable volume behind it (an unformatted card)
    fn letters() -> BTreeMap<u32, Vec<(char, Option<String>)>> {
        let bits = unsafe { GetLogicalDrives() };
        let mut disks: BTreeMap<u32, Vec<(char, Option<String>)>> = BTreeMap::new();
        for i in 0..26u8 {
            if bits & (1 << i) == 0 {
                continue;
            }
            let letter = (b'A' + i) as char;
            if let Some(disk) = disk_number(letter) {
                disks.entry(disk).or_default().push((letter, label(letter)));
            }
        }
        disks
    }

    /// The disk Windows runs from: the one under %SystemDrive% (C:), and
    /// under the Windows folder's drive if that is another
    fn system_disks() -> Vec<u32> {
        let mut letters: Vec<char> = Vec::new();
        for var in ["SystemDrive", "windir"] {
            if let Some(c) = std::env::var(var).ok().and_then(|v| v.chars().next()) {
                letters.push(c.to_ascii_uppercase());
            }
        }
        if letters.is_empty() {
            letters.push('C');
        }
        letters.into_iter().filter_map(disk_number).collect()
    }

    pub fn list() -> Vec<Card> {
        let mut letters = letters();
        let system_disks = system_disks();
        let mut mounted = MOUNTED.lock().unwrap();
        let mut cards = Vec::new();
        for disk in 0..32u32 {
            if system_disks.contains(&disk) {
                continue;
            }
            let Some((removable, product)) = describe(disk) else {
                mounted.retain(|&(d, _)| d != disk);
                continue;
            };
            // An empty slot in a reader answers, but has no size: no card
            let size = disk_size(disk);
            if !removable || size == 0 {
                mounted.retain(|&(d, _)| d != disk);
                continue;
            }
            // Tried again over the next polls while it has no readable letter:
            // right after a card goes in, Windows may not have its partitions
            // ready for the first try
            let named: Vec<&str> =
                letters.get(&disk).into_iter().flatten().filter_map(|(_, l)| l.as_deref()).collect();
            let games_missing = named.iter().any(|l| system_of(l).is_some()) && !named.iter().any(|l| is_games(l));
            let n = mounted.iter().find(|(d, _)| *d == disk).map_or(0, |(_, n)| *n);
            if (named.is_empty() || games_missing) && n < TRIES {
                mount_unlettered(disk);
                letters = self::letters();
                match mounted.iter_mut().find(|(d, _)| *d == disk) {
                    Some((_, n)) => *n += 1,
                    None => mounted.push((disk, 1)),
                }
            }
            let volumes: Vec<(char, String)> = letters
                .get(&disk)
                .map(|v| v.iter().filter_map(|(l, name)| Some((*l, name.clone()?))).collect())
                .unwrap_or_default();
            let system = volumes.iter().find_map(|(_, l)| system_of(l));
            let started = system.is_none() || volumes.iter().any(|(_, l)| is_games(l));
            let games = volumes.iter().find(|(_, l)| system.is_none() || is_games(l)).cloned();
            let reader = if product.is_empty() { format!("Removable drive {disk}") } else { product };
            let mut card = Card {
                id: format!("\\\\.\\PhysicalDrive{disk}"),
                name: reader.clone(),
                size_bytes: size,
                reader,
                locked: false,
                device: None,
                os: None,
                version: None,
                games: 0,
                songs: 0,
                books: 0,
                volume: None,
                started,
                pico8: None,
            };
            match games {
                Some((letter, l)) => {
                    card.name = if l.is_empty() { format!("{letter}:") } else { l };
                    read_contents(&mut card, Path::new(&format!("{letter}:\\")), system);
                }
                // Not started yet, or nothing readable on it: what its boot
                // partition says, if anything
                None => card.device = system,
            }
            cards.push(card);
        }
        cards
    }
}

pub fn list() -> Vec<Card> {
    system::list()
}

/// Whether `id` is a card of `size` bytes this computer has now: asked again
/// right before a disk is opened for writing, so nothing but a card from the
/// list, the one the player confirmed, is ever written. On Linux this runs in
/// the helper, as root: lsblk alone, mounting nothing.
pub fn is_card(id: &str, size: u64) -> bool {
    #[cfg(target_os = "linux")]
    let cards = system::lsblk().map(|json| system::parse(&json)).unwrap_or_default();
    #[cfg(not(target_os = "linux"))]
    let cards = list();
    cards.iter().any(|c| c.id == id && c.size_bytes == size && !c.locked)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fs::{create_dir_all, write};

    fn card() -> Card {
        Card { id: "t".into(), name: String::new(), size_bytes: 0, reader: String::new(), locked: false,
               device: None, os: None, version: None, games: 0, songs: 0, books: 0, volume: None, started: true,
               pico8: None }
    }

    #[test]
    fn reads_a_pixel_card() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-pixel");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        write(root.join("ZyperOS/VERSION"), "0.1.0\n").unwrap();
        create_dir_all(root.join("Roms/NES/.media")).unwrap();
        write(root.join("Roms/NES/Contra (USA).nes"), "").unwrap();
        write(root.join("Roms/NES/.hidden"), "").unwrap();
        create_dir_all(root.join("Roms/PS/Final Fantasy VII")).unwrap();
        create_dir_all(root.join("Music/Band/Album/.media")).unwrap();
        write(root.join("Music/Band/Album/01 Song.flac"), "").unwrap();
        write(root.join("Music/Band/Album/cover.jpg"), "").unwrap();
        write(root.join("Music/Singles.MP3"), "").unwrap();
        create_dir_all(root.join("Audiobooks/A Book")).unwrap();
        write(root.join("Audiobooks/Another.m4b"), "").unwrap();
        write(root.join("Audiobooks/notes.txt"), "").unwrap();

        let mut c = card();
        read_contents(&mut c, &root, Some(Device::Pixel2));
        assert_eq!(c.device, Some(Device::Pixel2));
        assert_eq!((c.os.as_deref(), c.version.as_deref()), (Some("ZyperOS"), Some("0.1.0")));
        assert_eq!((c.games, c.songs, c.books), (2, 2, 2));
        assert_eq!(c.pico8, None);
        // The player's PICO-8, with its version.txt
        create_dir_all(root.join("Bios/PICO-8")).unwrap();
        write(root.join("Bios/PICO-8/pico8_64"), "").unwrap();
        write(root.join("Bios/PICO-8/version.txt"), "0.2.7\n").unwrap();
        read_contents(&mut c, &root, Some(Device::Pixel2));
        assert_eq!(c.pico8.as_deref(), Some("0.2.7"));
        // A card with no ZyperOS isn't asked
        let mut other = card();
        read_contents(&mut other, &root, None);
        assert_eq!(other.pico8, None);
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn reads_a_card_from_before_zyperos() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-tortos");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("TortOS")).unwrap();
        write(root.join("TortOS/VERSION"), "2.1.1\n").unwrap();
        let mut c = card();
        read_contents(&mut c, &root, Some(Device::Pixel2));
        assert_eq!((c.os.as_deref(), c.version.as_deref()), (Some("TortOS"), Some("2.1.1")));
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn reads_a_native_brick_card() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-native-brick");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        write(root.join("ZyperOS/VERSION"), "0.1.0\n").unwrap();
        create_dir_all(root.join("Roms/NES")).unwrap();
        write(root.join("Roms/NES/Contra (USA).nes"), "").unwrap();
        let mut c = card();
        read_contents(&mut c, &root, Some(Device::Brick));
        assert_eq!(c.device, Some(Device::Brick));
        assert_eq!(c.version.as_deref(), Some("0.1.0"));
        assert_eq!(c.games, 1);
        let _ = fs::remove_dir_all(&root);
    }

    /// lsblk as Ubuntu 22.04 prints it, with a Pixel 2's card in a USB reader
    /// (TORTOS mounted by the desktop), the system's own disk, and an empty
    /// reader slot.
    #[cfg(target_os = "linux")]
    #[test]
    fn reads_lsblk() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":512110190592,"rm":false,"hotplug":false,"type":"disk","model":"Samsung SSD","label":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":512109142016,"rm":false,"hotplug":false,"type":"part","model":null,"label":null,"mountpoint":"/"}]},
          {"name":"sdb","path":"/dev/sdb","size":62534975488,"rm":true,"hotplug":true,"type":"disk","model":"USB3.0 CRW -SD","label":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"PX2BOOT","mountpoint":null},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":"rootfs","mountpoint":"/media/user/rootfs"},
                       {"name":"sdb3","path":"/dev/sdb3","size":62199431168,"rm":true,"hotplug":true,"type":"part","model":null,"label":"ZYPEROS","mountpoint":"/media/nonexistent/ZYPEROS"}]},
          {"name":"sdc","path":"/dev/sdc","size":0,"rm":true,"hotplug":true,"type":"disk","model":"Card Reader","label":null,"mountpoint":null}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.len(), 1, "only the card: not the system disk, not the empty slot");
        assert_eq!(cards[0].id, "/dev/sdb");
        assert_eq!(cards[0].name, "ZYPEROS");
        assert_eq!(cards[0].device, Some(Device::Pixel2));
        assert!(!cards[0].locked);
        let locked = json.replace(r#""size":62534975488,"rm":true,"#, r#""size":62534975488,"rm":true,"ro":true,"#);
        assert!(system::parse(&locked)[0].locked, "a card with its lock switch down");
        // And the strings older lsblk printed
        let old = json.replace("\"rm\":true", "\"rm\":\"1\"").replace("\"size\":62534975488", "\"size\":\"62534975488\"");
        assert_eq!(system::parse(&old).len(), 1);
    }

    /// A Brick card with its own system, started (TORTOS made by its first
    /// start) and not, with the desktop mounting its squashfs root as well.
    #[cfg(target_os = "linux")]
    #[test]
    fn reads_lsblk_brick() {
        let started = r#"{"blockdevices": [
          {"name":"sdb","path":"/dev/sdb","size":63864569856,"rm":true,"hotplug":true,"type":"disk","model":"USB3.0 CRW -SD","label":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"BRICKBOOT","mountpoint":"/media/user/BRICKBOOT"},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"mountpoint":"/media/user/disk"},
                       {"name":"sdb3","path":"/dev/sdb3","size":16777216,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"mountpoint":null},
                       {"name":"sdb4","path":"/dev/sdb4","size":63508054016,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","mountpoint":"/media/nonexistent/TORTOS"}]}
        ]}"#;
        let cards = system::parse(started);
        assert_eq!(cards.len(), 1);
        assert_eq!((cards[0].name.as_str(), cards[0].started), ("TORTOS", true));
        assert_eq!(cards[0].device, Some(Device::Brick));
        assert_eq!(cards[0].volume.as_deref(), Some("/media/nonexistent/TORTOS"), "the games partition, not the root");

        let fresh = started.replace(r#",
                       {"name":"sdb4","path":"/dev/sdb4","size":63508054016,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","mountpoint":"/media/nonexistent/TORTOS"}"#, "");
        let cards = system::parse(&fresh);
        assert_eq!((cards[0].started, cards[0].volume.as_deref()), (false, None), "never the root");
        assert_eq!(cards[0].device, Some(Device::Brick));
    }

    /// A Brick card whose games partition the desktop hasn't mounted: that one
    /// is to be mounted, never its Linux system partitions, never another disk
    #[cfg(target_os = "linux")]
    #[test]
    fn finds_partitions_to_mount() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":512110190592,"rm":false,"hotplug":false,"type":"disk","model":"SSD","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":512109142016,"rm":false,"hotplug":false,"type":"part","model":null,"label":null,"fstype":"vfat","mountpoint":null}]},
          {"name":"sdb","path":"/dev/sdb","size":126437294080,"rm":true,"hotplug":true,"type":"disk","model":"USB3.0 CRW -SD","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":67108864,"rm":true,"hotplug":true,"type":"part","model":null,"label":"BRICKBOOT","fstype":"vfat","mountpoint":"/media/ubuntu/BRICKBOOT"},
                       {"name":"sdb2","path":"/dev/sdb2","size":268435456,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"fstype":"squashfs","mountpoint":null},
                       {"name":"sdb3","path":"/dev/sdb3","size":16777216,"rm":true,"hotplug":true,"type":"part","model":null,"label":null,"fstype":"ext4","mountpoint":null},
                       {"name":"sdb4","path":"/dev/sdb4","size":126084972544,"rm":true,"hotplug":true,"type":"part","model":null,"label":"TORTOS","fstype":"exfat","mountpoint":null}]}
        ]}"#;
        assert_eq!(system::unmounted(json), vec![("/dev/sdb".to_string(), "/dev/sdb4".to_string())]);
    }

    /// A live USB stick the system runs from is never offered, removable as
    /// it is; a card and a flash drive mounted where desktops mount them are
    #[cfg(target_os = "linux")]
    #[test]
    fn never_offers_a_live_stick() {
        let json = r#"{"blockdevices": [
          {"name":"sda","path":"/dev/sda","size":128043712512,"rm":true,"hotplug":true,"type":"disk","model":"USB stick","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sda1","path":"/dev/sda1","size":6442450944,"rm":true,"hotplug":true,"type":"part","model":null,"label":"Ubuntu 26.04.1 LTS amd64","fstype":"iso9660","mountpoint":"/cdrom"},
                       {"name":"sda2","path":"/dev/sda2","size":5242880,"rm":true,"hotplug":true,"type":"part","model":null,"label":"ESP","fstype":"vfat","mountpoint":"/run/media/ubuntu/ESP"},
                       {"name":"sda4","path":"/dev/sda4","size":121000000000,"rm":true,"hotplug":true,"type":"part","model":null,"label":"writable","fstype":"ext4","mountpoint":"/var/crash"}]},
          {"name":"sdb","path":"/dev/sdb","size":2021654016,"rm":true,"hotplug":true,"type":"disk","model":"Flash","label":null,"fstype":null,"mountpoint":null,
           "children":[{"name":"sdb1","path":"/dev/sdb1","size":2019229696,"rm":true,"hotplug":true,"type":"part","model":null,"label":"SYSTEMS","fstype":"exfat","mountpoint":"/run/media/ubuntu/SYSTEMS"}]}
        ]}"#;
        let cards = system::parse(json);
        assert_eq!(cards.iter().map(|c| c.id.as_str()).collect::<Vec<_>>(), vec!["/dev/sdb"]);
        assert!(system::unmounted(json).is_empty(), "nothing of the live stick's is mounted by the installer");
    }

    /// lsblk output captured on a real machine, parsed: LSBLK_JSON=file
    /// cargo test lsblk_file -- --ignored --nocapture
    #[cfg(target_os = "linux")]
    #[test]
    #[ignore]
    fn lsblk_file() {
        let json = fs::read_to_string(std::env::var("LSBLK_JSON").expect("LSBLK_JSON")).unwrap();
        for c in system::parse(&json) {
            println!("{c:?}");
        }
    }

    /// What this computer's cards are, printed: `cargo test print_cards --
    /// --ignored --nocapture`. Reads only.
    #[test]
    #[ignore]
    fn print_cards() {
        for c in list() {
            println!("{c:?}");
        }
    }

    #[test]
    fn a_blank_card_is_no_device() {
        let root = std::env::temp_dir().join("zyperos-installer-cards-blank");
        let _ = fs::remove_dir_all(&root);
        create_dir_all(root.join("ZyperOS")).unwrap();
        let mut c = card();
        read_contents(&mut c, &root, None);
        assert_eq!((c.device, c.os.as_deref()), (None, None), "a folder alone, without a boot partition, is not a system");
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn knows_the_games_partition() {
        assert!(is_games("ZYPEROS") && is_games("TORTOS"));
        assert!(!is_games("PX2BOOT") && !is_games("rootfs") && !is_games(""));
        assert_eq!(system_of("PX2BOOT"), Some(Device::Pixel2));
        assert_eq!(system_of("BRICKBOOT"), Some(Device::Brick));
        assert_eq!(system_of("SMARTBOOT"), Some(Device::SmartPro));
        assert_eq!(system_of("R36SBOOT"), Some(Device::R36s));
        assert_eq!(system_of("EMUELEC"), None);
    }

    #[test]
    fn the_smart_pro_is_on_the_bricks_system() {
        assert_eq!(Device::from_id("smartpro"), Some(Device::SmartPro));
        // Its closed files and its update are the Brick's; the Pixel 2's are not
        assert!(Device::SmartPro.on_brick_system() && Device::Brick.on_brick_system());
        assert!(!Device::Pixel2.on_brick_system());
        // The R36S's card is the Pixel 2's layout: the Pixel 2's update
        assert!(!Device::R36s.on_brick_system());
        assert_eq!(Device::from_id("r36s"), Some(Device::R36s));
    }

    /// The page offers the devices this installer's release carries from the
    /// start (app.js's CARRIED): config/devices, the list tools/release.sh
    /// builds an image for each of, every one a device this installer knows
    #[test]
    fn the_page_offers_the_devices_its_release_carries() {
        let config = include_str!("../../../config/devices");
        let carried: Vec<&str> =
            config.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#')).collect();
        assert!(carried.contains(&"pixel2"), "config/devices: {carried:?}");
        for id in &carried {
            assert!(Device::from_id(id).is_some(), "config/devices names {id}, which this installer doesn't know");
        }
        let js = include_str!("../../ui/app.js");
        let start = js.find("/* carried-devices */").expect("app.js's CARRIED") + "/* carried-devices */".len();
        let end = js.find("/* /carried-devices */").expect("its end");
        let page: Vec<String> = serde_json::from_str(&js[start..end]).unwrap();
        assert_eq!(page, carried, "app.js's CARRIED is not config/devices");
    }

    #[test]
    fn names_each_device_as_zyperos_does() {
        for d in Device::ALL {
            assert_eq!(Device::from_id(d.id()), Some(d));
            // The page gets the same word from serde as from id()
            assert_eq!(serde_json::to_string(&d).unwrap(), format!("\"{}\"", d.id()));
        }
        assert_eq!(Device::from_id("pixel2"), Some(Device::Pixel2));
        assert_eq!(Device::from_id("brick"), Some(Device::Brick));
        assert_eq!(Device::from_id("Pixel2"), None);
        assert_eq!(Device::from_id("brickpro"), None);
    }

    #[cfg(target_os = "macos")]
    #[test]
    fn names_the_whole_disk() {
        assert_eq!(system::whole("disk0s2"), "disk0");
        assert_eq!(system::whole("disk28"), "disk28");
        assert_eq!(system::whole("disk3s1s1"), "disk3");
        assert_eq!(system::whole(""), "");
    }
}
