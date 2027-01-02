//! Frame Finger Tuning desktop control center. All potentially blocking tasks run off the UI thread.
use super::language::tr;
use super::*;
use eframe::egui::{
    self as e, pos2, vec2, Align2, Color32 as C, FontId, RichText as T, Stroke, Vec2,
};
use std::{
    collections::VecDeque,
    path::Path,
    sync::mpsc::{self, Receiver},
    thread,
    time::Duration,
};
// Preview palette (index-v10): green = ok/confirmed, blue = input,
// red = destructive. The window is always dark (see style()).
const BG: C = C::from_rgb(11, 17, 24);
const PANEL: C = C::from_rgb(17, 28, 40);
const CARD2: C = C::from_rgb(10, 18, 28);
const EDGE: C = C::from_rgb(34, 56, 76);
const TEXT: C = C::from_rgb(232, 241, 245);
const MUTED: C = C::from_rgb(143, 166, 179);
const FAINT: C = C::from_rgb(95, 118, 132);
const GREEN: C = C::from_rgb(53, 208, 165);
const GREEN_DARK: C = C::from_rgb(18, 59, 49);
const DARK_FG: C = C::from_rgb(6, 35, 27);
const BTN: C = C::from_rgb(29, 48, 69);
const AMBER: C = C::from_rgb(251, 191, 36);
const RED: C = C::from_rgb(243, 184, 198);
const DANGER_BG: C = C::from_rgb(58, 36, 48);
fn address(v: &str) -> io::Result<Ipv4Addr> {
    host(v.trim()).ok_or_else(|| io::Error::other(headset::INVALID))
}
fn file(p: &Path) -> String {
    fs::read_to_string(p).unwrap_or_default()
}
// Windows can expose a transient sharing violation as a status snapshot
// is replaced. Retry once, never keep reporting an expired snapshot.
fn snapshot(p: &Path) -> String {
    match fs::read_to_string(p) {
        Ok(s) if !s.is_empty() => s,
        _ => file(p),
    }
}
fn fresh(p: &Path, limit: u64) -> bool {
    p.metadata()
        .and_then(|m| m.modified())
        .ok()
        .and_then(|t| t.elapsed().ok())
        .is_some_and(|d| d.as_secs() < limit)
}
fn get(s: &str, k: &str) -> String {
    s.split_whitespace()
        .find_map(|v| v.strip_prefix(k))
        .unwrap_or("")
        .into()
}
// Compare consecutive driver snapshots. Older drivers only report counters.
// Even on newer drivers a busy pose slot can briefly hide a successful submission.
#[derive(Default, Clone, PartialEq)]
struct SubmissionCounters {
    pid: u32,
    counts: [u64; 2],
    changed: [Option<Instant>; 2],
}
impl SubmissionCounters {
    fn read(&mut self, drv: &str, connected: bool, now: Instant) -> (u8, u8) {
        if !connected {
            *self = Self::default();
            return (0, 0);
        }
        let reported = submission_state(drv, true);
        let modern = drv.contains("synced=");
        let pair = |k: &str| drv.split_once(k)?.1.split_once(']')?.0.split_once(',');
        let Some((l, r)) = pair("submitted=[") else {
            return reported;
        };
        let (Ok(left), Ok(right), Ok(pid)) = (
            l.trim().parse::<u64>(),
            r.trim().parse::<u64>(),
            get(drv, "pid=").parse::<u32>(),
        ) else {
            return reported;
        };
        let Some((l, r)) = pair("active=[") else {
            return reported;
        };
        let active = [l.trim() == "true", r.trim() == "true"];
        let (mut rx, mut synced) = reported;
        let mask = get(drv, "hands=")
            .parse::<u8>()
            .ok()
            .filter(|m| *m <= 3)
            .unwrap_or(0);
        for (i, n) in [left, right].into_iter().enumerate() {
            if modern {
                // An advancing counter confirms delivery only when the newest
                // packet still contains this hand. Expire after one report.
                if pid != self.pid || n < self.counts[i] || mask & (1 << i) == 0 {
                    self.changed[i] = None;
                } else if n > self.counts[i] {
                    self.changed[i] = Some(now);
                }
                if self.changed[i]
                    .is_some_and(|t| now.duration_since(t) < Duration::from_millis(400))
                {
                    rx |= 1 << i;
                    synced |= 1 << i;
                }
                self.counts[i] = n;
                continue;
            }
            if self.pid != pid || n < self.counts[i] || !active[i] {
                self.changed[i] = None;
            } else if n > self.counts[i] {
                self.changed[i] = Some(now);
            }
            self.counts[i] = n;
            if active[i] {
                rx |= 1 << i;
                if self.changed[i]
                    .is_some_and(|t| now.duration_since(t) < Duration::from_millis(1600))
                {
                    synced |= 1 << i;
                }
            }
        }
        self.pid = pid;
        (rx, synced)
    }
}
#[derive(Default, Clone, PartialEq)]
struct Monitor {
    running: bool,
    installed: bool,
    paired: bool,
    enabled: bool,
    link: bool,
    hands: u8,
    received: u8,
    hz: Option<f32>,
    hand_hz: [Option<f32>; 2],
    direct: Option<bool>,
    missed: u32,
    gaps: [u64; 3],
    mode: u8,
    issue: String,
    driver: bool,
}
fn submission_state(drv: &str, connected: bool) -> (u8, u8) {
    if !connected {
        return (0, 0);
    }
    let bits = |key| {
        get(drv, key)
            .parse::<u8>()
            .ok()
            .filter(|v| *v <= 3)
            .unwrap_or_default()
    };
    let rx = bits("received=");
    (rx, rx & bits("synced="))
}
fn hand_rates(drv: &str, current: bool, received: u8) -> [Option<f32>; 2] {
    std::array::from_fn(|i| {
        if !current || received & (1 << i) == 0 {
            return None;
        }
        get(drv, ["left_hz=", "right_hz="][i])
            .parse::<f32>()
            .ok()
            .filter(|n| n.is_finite() && (0.0..=1000.).contains(n))
    })
}
fn hz_text(v: Option<f32>) -> String {
    v.map_or_else(|| "— Hz".into(), |rate| format!("{rate:.1} Hz"))
}
fn relay_rate(rates: &str, link: bool) -> Option<f32> {
    if !link {
        return None;
    }
    if get(rates, "hands=") == "0" {
        return Some(0.);
    }
    let rate = get(rates, "valid_hz=");
    (if rate.is_empty() {
        get(rates, "output_hz=")
    } else {
        rate
    })
    .parse::<f32>()
    .ok()
    .filter(|v| v.is_finite() && (0.0..=1000.).contains(v))
}
impl Monitor {
    fn read(dir: &Path, counters: &mut SubmissionCounters) -> Self {
        let (drv, age) = pc_status::read(dir).unwrap_or_else(|_| (String::new(), u64::MAX));
        let rp = dir.join("rates.txt");
        let relay = snapshot(&dir.join("auto-status.txt"));

        let rates = snapshot(&rp);
        let enabled = dir.join("auto.enabled").exists();
        let driver = dir
            .join("framecurl_link/bin/win64/driver_framecurl_link.dll")
            .is_file();
        let running = age < 5000 && drv.contains(" ready devices=");
        let paired = dir.join("peer.bin").is_file();
        let installed = reg().is_ok();
        let issue = if !installed {
            "请先安装并运行一次 SteamVR"
        } else if drv.contains("unsupported-layout") || drv.contains("unsupported-api") {
            "当前驱动接口不可用，已保留原生输入"
        } else if driver && matches!(drv.split_whitespace().nth(1), Some("socket-error"|"port-error"|"status-error"|"stream-busy")) {
            "电脑驱动初始化失败，请复制执行日志后重启 SteamVR。"
        } else if enabled && relay.contains("pairing-") {
            "配对信息失效，请重新配对"
        } else {
            ""
        };
        let direct = match get(&rates, "direct=").as_str() {
            "1" => Some(true),
            "0" => Some(false),
            _ => None,
        };
        let current_rates = if direct.is_some() {
            fresh(&rp, 2) && get(&rates, "pid=") == get(&relay, "pid=")
        } else {
            fresh(&rp, 7)
        };
        let link = running
            && enabled
            && paired
            && driver
            && relay.contains(" connected ")
            && current_rates;
        let (mut received, mut hands) = counters.read(&drv, link && age < 2000, Instant::now());
        let hz = relay_rate(&rates, link);
        if link && direct.is_some() {
            // A fresh zero-hand heartbeat takes priority over the older driver
            // snapshot. Never infer successful submission from relay Hz alone.
            let mask = get(&rates, "hands=")
                .parse::<u8>()
                .ok()
                .filter(|m| *m <= 3)
                .unwrap_or(0);
            received &= mask;
            hands &= mask;
        }
        Self {
            installed,
            paired,
            driver,
            enabled,
            running,
            link,
            hands,
            received,
            hz,
            hand_hz: hand_rates(&drv, link && age < 1000, received),
            direct,
            gaps: ["held_ticks=", "expirations=", "max_gap_ms="]
                .map(|key| get(&rates, key).parse().unwrap_or(0)),
            missed: get(&rates, "missed=").parse().unwrap_or(0),
            issue: issue.into(),
            mode: get(&relay, "mode=").parse().unwrap_or_default(),
        }
    }
    fn prompt(&self) -> (&str, &str, C) {
        if !self.issue.is_empty() {
            return ("需要检查", &self.issue, RED);
        }
        if !self.paired {
            return (
                "准备连接头显",
                "选择头显 IP，输入密码，点击「一键安装」。",
                MUTED,
            );
        }
        if !self.driver {
            return ("等待安装电脑驱动", "请在下方安装电脑驱动并配对。", AMBER);
        }
        if !self.enabled {
            return (
                "自动同步已暂停",
                "点击「一键启用」。配对信息和校准设置仍然保留。",
                AMBER,
            );
        }
        if !self.running {
            return (
                "等待 SteamVR",
                "启动电脑端 SteamVR 后会自动加载驱动。",
                AMBER,
            );
        }
        if !self.link {
            return (
                "等待串流",
                "在头显中启动 Steam Link 并连接这台电脑。",
                AMBER,
            );
        }
        if self.hands == 3 {
            return (
                "双手同步中",
                "现在可以进入游戏。关闭此窗口不会停止自动同步。",
                GREEN,
            );
        }
        if self.hands > 0 {
            return (
                "单手同步中",
                "请唤醒另一只手柄，检查两端面板是否已收起。",
                AMBER,
            );
        }
        if self.received != 0 {
            return (
                "已收到手骨",
                "等待 SteamVR 提交手骨，请检查手柄连接并收起面板。",
                AMBER,
            );
        }
        if self.hz.is_some_and(|f| f > 0.) {
            return (
                "正在发送手骨",
                "等待电脑驱动确认接收，请检查驱动状态。",
                AMBER,
            );
        }
        if self.mode == 0 {
            return (
                "等待手骨映射",
                "请唤醒双手柄，检查头显调校应用中的手骨模式。",
                AMBER,
            );
        }
        (
            "串流已连接",
            if self.direct == Some(true) {
                "暂无手骨帧，请唤醒手柄并检查头显调校应用。"
            } else {
                "旧版同步可能受仪表板影响，请点击「一键升级」更新两端。"
            },
            AMBER,
        )
    }
}
// Only read the last reported version when copying diagnostics.
fn logged_steamvr_version() -> String {
    if let Ok(base) = local() {
        let meta = file(&base.join("openvr/openvrpaths.vrpath"));
        if let Ok(json) = serde_json::from_str::<serde_json::Value>(&meta) {
            if let Some(log) = json["log"][0].as_str() {
                if let Ok(f) = fs::File::open(Path::new(log).join("vrserver.txt")) {
                    let mut buf = [0u8; 4096];
                    let n = (&f).read(&mut buf).unwrap_or(0);
                    let log = String::from_utf8_lossy(&buf[..n]);
                    if let Some((_, s)) = log.split_once("vrserver ") {
                        let v = s.split_whitespace().next().unwrap_or("");
                        if v.split('.').count() == 3
                            && v.split('.').all(|n| {
                                !n.is_empty()
                                    && n.len() <= 3
                                    && n.bytes().all(|b| b.is_ascii_digit())
                            })
                        {
                            return v.to_owned();
                        }
                    }
                }
            }
        }
    }
    "unknown".into()
}
fn style(ctx: &e::Context) {
    // eframe 0.31 has no follow_system_theme/default_theme options; the
    // theme lives in egui. Pin dark so a light Windows theme cannot turn
    // text inputs white, and install the same visuals for both slots.
    ctx.set_theme(e::ThemePreference::Dark);
    let mut f = e::FontDefinitions::default();
    let fonts = PathBuf::from(std::env::var_os("SystemRoot").unwrap_or_default()).join("Fonts");
    for name in [
        if language::code() == "ja" {
            "YuGothM.ttc"
        } else {
            "msyh.ttc"
        },
        "msyh.ttc",
        "msyh.ttf",
        "simhei.ttf",
        "simsun.ttc",
        "msjh.ttc",
        "meiryo.ttc",
        "msgothic.ttc",
    ] {
        if let Ok(bytes) = fs::read(fonts.join(name)) {
            f.font_data
                .insert("cn".into(), e::FontData::from_owned(bytes).into());
            f.families
                .get_mut(&e::FontFamily::Proportional)
                .unwrap()
                .insert(0, "cn".into());
            // Activity log is monospace; without this fallback Japanese
            // (and Chinese) log text renders as tofu. Append so Latin
            // text keeps the default monospace face.
            f.families
                .get_mut(&e::FontFamily::Monospace)
                .unwrap()
                .push("cn".into());
            break;
        }
    }
    ctx.set_fonts(f);
    let mut v = e::Visuals::dark();
    v.override_text_color = Some(TEXT);
    v.panel_fill = BG;
    v.window_fill = PANEL;
    v.faint_bg_color = CARD2;
    // TextEdit background (IP address and password fields).
    v.extreme_bg_color = CARD2;
    v.hyperlink_color = GREEN;
    v.selection.bg_fill = GREEN_DARK;
    v.selection.stroke = Stroke::new(1.5_f32, GREEN);
    v.widgets.noninteractive.bg_fill = PANEL;
    v.widgets.noninteractive.bg_stroke = Stroke::new(1_f32, EDGE);
    for visuals in [
        &mut v.widgets.inactive,
        &mut v.widgets.hovered,
        &mut v.widgets.active,
        &mut v.widgets.open,
        &mut v.widgets.noninteractive,
    ] {
        visuals.corner_radius = e::CornerRadius::same(10);
        visuals.expansion = 0.;
    }
    v.widgets.inactive.bg_fill = BTN;
    v.widgets.inactive.bg_stroke = Stroke::new(1_f32, EDGE);
    v.widgets.hovered.bg_fill = BTN;
    v.widgets.hovered.bg_stroke = Stroke::new(1_f32, C::from_rgb(70, 105, 138));
    v.widgets.active.bg_fill = BTN;
    v.widgets.active.bg_stroke = Stroke::new(1_f32, GREEN);
    ctx.set_visuals_of(e::Theme::Dark, v.clone());
    ctx.set_visuals_of(e::Theme::Light, v);
    ctx.style_mut(|s| {
        s.spacing.item_spacing = vec2(GAP, 10.);
        s.text_styles
            .insert(e::TextStyle::Body, FontId::proportional(16.));
        s.text_styles
            .insert(e::TextStyle::Button, FontId::proportional(16.));
        s.text_styles
            .insert(e::TextStyle::Small, FontId::proportional(13.5));
        s.text_styles
            .insert(e::TextStyle::Heading, FontId::proportional(24.));
    });
}
// Button dimensions from the preview (848px window, 22px padding):
//   normal   h44  font14    padding 12x8   radius10
//   main     h54  font16    padding 15     radius10
//   main+sub h72  font16/11.5              radius10
//   small    h36  font13    padding 9x6    radius10
//   tab      h42  font14    padding 11     radius10
//   language h36  font12.5  padding 8x12   radius9
//   input    h~48 font15    padding 12x14  radius10
//   card     padding18 radius13, subcard padding14 radius11, row gap9
const BTN_H: f32 = 48.;
const BTN_MAIN_H: f32 = 58.;
const BTN_SUB_H: f32 = 78.;
const BTN_SMALL_H: f32 = 40.;
const TAB_H: f32 = 46.;
const LANG_H: f32 = 40.;
const ROW_HEIGHT: f32 = BTN_H;
const GAP: f32 = 9.;
const INPUT_MARGIN: i8 = 14;
// Yu Gothic Medium glyphs sit above the line-box centre in egui, so
// Japanese button text is shifted down; YaHei (zh/en) needs no shift.
fn text_dy(size: f32) -> f32 {
    if language::code() == "ja" {
        size * 0.09
    } else {
        0.
    }
}
// All buttons are painted by hand so the text can be centred optically
// (see text_dy) and long labels shrink instead of overflowing the row.
fn button_paint(
    ui: &mut e::Ui,
    label: &str,
    w: f32,
    h: f32,
    fill: C,
    fg: C,
    size: f32,
    stroke: Stroke,
    sub: Option<(&str, C)>,
) -> bool {
    let (rect, response) = ui.allocate_exact_size(vec2(w, h), e::Sense::click());
    response.widget_info(|| {
        e::WidgetInfo::labeled(e::WidgetType::Button, ui.is_enabled(), label)
    });
    let enabled = ui.is_enabled();
    let (mut fill, mut fg, mut stroke) = (fill, fg, stroke);
    if !enabled {
        fill = fill.gamma_multiply(0.45);
        fg = fg.gamma_multiply(0.45);
        stroke.color = stroke.color.gamma_multiply(0.45);
    } else if response.hovered() {
        fill = fill.gamma_multiply(1.18);
    }
    if response.has_focus() {
        stroke = Stroke::new(2_f32, TEXT);
    }
    let painter = ui.painter_at(rect);
    painter.rect(rect, 10., fill, stroke, e::StrokeKind::Inside);
    let fit = |text: &str, size: f32| {
        let width = painter
            .layout_no_wrap(text.to_owned(), FontId::proportional(size), fg)
            .size()
            .x;
        if width > w - 16. && width > 0. {
            size * (w - 16.) / width
        } else {
            size
        }
    };
    let size = fit(label, size);
    let cy = rect.center().y;
    let (main_y, sub) = match sub {
        Some((text, color)) => (cy - 11., Some((text, color))),
        None => (cy, None),
    };
    painter.text(
        pos2(rect.center().x, main_y + text_dy(size)),
        Align2::CENTER_CENTER,
        label,
        FontId::proportional(size),
        fg,
    );
    if let Some((text, color)) = sub {
        let sub_size = fit(text, 13.);
        painter.text(
            pos2(rect.center().x, cy + 13. + text_dy(sub_size)),
            Align2::CENTER_CENTER,
            text,
            FontId::proportional(sub_size),
            if enabled { color } else { color.gamma_multiply(0.45) },
        );
    }
    response
        .on_hover_cursor(e::CursorIcon::PointingHand)
        .clicked()
}
fn button(ui: &mut e::Ui, t: &str, w: f32, on: bool) -> bool {
    button_h(ui, t, w, BTN_H, on)
}
fn button_h(ui: &mut e::Ui, t: &str, w: f32, h: f32, on: bool) -> bool {
    button_paint(
        ui,
        tr(t),
        w,
        h,
        if on { GREEN } else { BTN },
        if on { DARK_FG } else { TEXT },
        if h <= BTN_SMALL_H { 14. } else { 16. },
        Stroke::NONE,
        None,
    )
}
// Display text that is already translated (contains a value).
fn button_text(ui: &mut e::Ui, label: &str, w: f32, on: bool) -> bool {
    button_paint(
        ui,
        label,
        w,
        BTN_H,
        if on { GREEN } else { BTN },
        if on { DARK_FG } else { TEXT },
        16.,
        Stroke::NONE,
        None,
    )
}
fn button_color(ui: &mut e::Ui, t: &str, w: f32, fill: C, fg: C) -> bool {
    button_paint(ui, tr(t), w, BTN_H, fill, fg, 16., Stroke::NONE, None)
}
fn button_outline(
    ui: &mut e::Ui,
    t: &str,
    w: f32,
    h: f32,
    fill: C,
    fg: C,
    border: C,
) -> bool {
    button_paint(
        ui,
        tr(t),
        w,
        h,
        fill,
        fg,
        if h <= BTN_SMALL_H { 14. } else { 16. },
        Stroke::new(1_f32, border),
        None,
    )
}
fn button_main(ui: &mut e::Ui, t: &str, sub: Option<&str>, w: f32) -> bool {
    button_paint(
        ui,
        tr(t),
        w,
        if sub.is_some() { BTN_SUB_H } else { BTN_MAIN_H },
        GREEN,
        DARK_FG,
        18.,
        Stroke::NONE,
        sub.map(|s| (tr(s), C::from_rgb(11, 74, 58))),
    )
}
fn button_danger(ui: &mut e::Ui, t: &str, w: f32) -> bool {
    button_color(ui, t, w, DANGER_BG, RED)
}
// The whole tile is clickable, and keyboard focus follows the same outline.
fn choice(ui: &mut e::Ui, size: Vec2, label: &str, selected: bool, toggle: bool) -> e::Response {
    let (rect, response) = ui.allocate_exact_size(size, e::Sense::click());
    let selected = if response.clicked() {
        !toggle || !selected
    } else {
        selected
    };
    response.widget_info(|| {
        e::WidgetInfo::selected(
            if toggle {
                e::WidgetType::Checkbox
            } else {
                e::WidgetType::RadioButton
            },
            ui.is_enabled(),
            selected,
            label,
        )
    });
    let hovered = response.hovered() || response.has_focus();
    let bg = match (selected, hovered) {
        (true, _) => C::from_rgb(13, 42, 35),
        (false, true) => BTN,
        (false, false) => C::from_rgb(20, 33, 47),
    };
    let accent = if selected { GREEN } else { MUTED };
    let outline = if response.has_focus() {
        Stroke::new(2_f32, TEXT)
    } else if selected {
        Stroke::new(1_f32, GREEN)
    } else {
        Stroke::new(1_f32, EDGE)
    };
    let painter = ui.painter_at(rect);
    painter.rect(rect, 10., bg, outline, e::StrokeKind::Inside);
    let cy = rect.center().y;
    let (left, right) = if toggle {
        let track = e::Rect::from_center_size(pos2(rect.right() - 31., cy), vec2(36., 20.));
        painter.rect_filled(
            track,
            10.,
            if selected {
                GREEN
            } else {
                C::from_rgb(58, 79, 99)
            },
        );
        painter.circle_filled(
            track.center() + vec2(if selected { 8. } else { -8. }, 0.),
            7.,
            if selected { DARK_FG } else { TEXT },
        );
        (rect.left() + 13., track.left() - 8.)
    } else {
        let c = pos2(rect.left() + 20., cy);
        painter.circle_stroke(c, 8., Stroke::new(1.6_f32, accent));
        if selected {
            painter.circle_filled(c, 4.5, GREEN);
        }
        (rect.left() + 37., rect.right() - 12.)
    };
    let mut font = FontId::proportional(15.5);
    let text_color = if selected {
        GREEN
    } else {
        C::from_rgb(185, 205, 216)
    };
    let width = painter
        .layout_no_wrap(label.to_owned(), font.clone(), text_color)
        .size()
        .x;
    if width > right - left {
        font.size *= ((right - left - 2.) / width).min(1.);
    }
    painter.text(
        pos2(left, cy + text_dy(font.size)),
        Align2::LEFT_CENTER,
        label,
        font,
        text_color,
    );
    response.on_hover_cursor(e::CursorIcon::PointingHand)
}
// Checkbox row; the whole row is one hit target.
fn save_toggle(ui: &mut e::Ui, save: &mut bool, width: f32) -> e::Response {
    let (rect, mut response) =
        ui.allocate_exact_size(vec2(width, ROW_HEIGHT), e::Sense::click());
    if response.clicked() {
        *save = !*save;
        response.mark_changed();
    }
    response.widget_info(|| {
        e::WidgetInfo::selected(
            e::WidgetType::Checkbox,
            ui.is_enabled(),
            *save,
            tr("保存凭据"),
        )
    });
    let painter = ui.painter_at(rect);
    if response.hovered() || response.has_focus() {
        painter.rect_filled(rect, 10., C::from_rgb(20, 33, 47));
    }
    let cy = rect.center().y;
    let box_rect = e::Rect::from_center_size(pos2(rect.left() + 14., cy), vec2(20., 20.));
    painter.rect(
        box_rect,
        5.,
        if *save { GREEN } else { CARD2 },
        Stroke::new(1_f32, if *save { GREEN } else { EDGE }),
        e::StrokeKind::Inside,
    );
    if *save {
        let c = box_rect.center();
        painter.line_segment(
            [c + vec2(-5., 0.), c + vec2(-1.5, 4.)],
            Stroke::new(2.2_f32, DARK_FG),
        );
        painter.line_segment(
            [c + vec2(-1.5, 4.), c + vec2(5.5, -4.5)],
            Stroke::new(2.2_f32, DARK_FG),
        );
    }
    painter.text(
        pos2(rect.left() + 36., cy + text_dy(14.)),
        Align2::LEFT_CENTER,
        tr("保存凭据"),
        FontId::proportional(14.),
        MUTED,
    );
    response.on_hover_cursor(e::CursorIcon::PointingHand)
}
fn card(ui: &mut e::Ui, body: impl FnOnce(&mut e::Ui)) {
    e::Frame::new()
        .fill(PANEL)
        .stroke(Stroke::new(1.0_f32, EDGE))
        .corner_radius(13.)
        .inner_margin(18)
        .show(ui, |u| {
            u.set_min_width(u.available_width());
            body(u);
        });
}
fn subcard(ui: &mut e::Ui, body: impl FnOnce(&mut e::Ui)) {
    e::Frame::new()
        .fill(C::from_rgb(20, 33, 47))
        .stroke(Stroke::new(1.0_f32, EDGE))
        .corner_radius(11.)
        .inner_margin(14)
        .show(ui, |u| {
            u.set_min_width(u.available_width());
            body(u);
        });
}
fn note_box(ui: &mut e::Ui, warn: bool, body: impl FnOnce(&mut e::Ui)) {
    e::Frame::new()
        .fill(if warn { C::from_rgb(36, 29, 13) } else { CARD2 })
        .stroke(Stroke::new(
            1.0_f32,
            if warn {
                C::from_rgb(107, 85, 24)
            } else {
                C::from_rgb(53, 83, 110)
            },
        ))
        .corner_radius(11.)
        .inner_margin(e::Margin::symmetric(14, 12))
        .show(ui, |u| {
            u.set_min_width(u.available_width());
            body(u);
        });
}
fn error_box(ui: &mut e::Ui, body: impl FnOnce(&mut e::Ui)) {
    e::Frame::new()
        .fill(DANGER_BG)
        .stroke(Stroke::new(1.0_f32, C::from_rgb(107, 58, 74)))
        .corner_radius(11.)
        .inner_margin(e::Margin::symmetric(16, 14))
        .show(ui, |u| {
            u.set_min_width(u.available_width());
            body(u);
        });
}
// Overall text was a touch small on the desktop; bump every label
// size here so call sites keep their relative hierarchy. Buttons
// shrink-to-fit separately, so wider text cannot overflow a row.
fn bump(sz: f32) -> f32 {
    if sz <= 14. {
        sz + 2.
    } else if sz <= 17. {
        sz + 1.5
    } else {
        sz + 1.
    }
}
fn label(ui: &mut e::Ui, s: &str, sz: f32, c: C) {
    ui.label(T::new(tr(s)).size(bump(sz)).color(c));
}
fn label_bold(ui: &mut e::Ui, s: &str, sz: f32, c: C) {
    ui.label(T::new(tr(s)).size(bump(sz)).color(c).strong());
}
// Log lines are stored already translated; match keywords in all three
// languages. Green = ok, amber = warning/error, muted = device detail.
fn log_color(line: &str) -> C {
    const BAD: [&str; 12] = [
        "失败", "错误", "无法", "超时", "中断", "失敗", "できません", "タイムアウト",
        "failed", "error", "cannot", "timed out",
    ];
    const GOOD: [&str; 10] = [
        "[ok", "完成", "成功", "正常", "完了", "同期中", "接続できました",
        "complete", "synced", "verified",
    ];
    if line.contains("rc=") && !line.contains("[ok") || BAD.iter().any(|k| line.contains(k)) {
        AMBER
    } else if GOOD.iter().any(|k| line.contains(k)) {
        GREEN
    } else if line.contains("Frame ·") || line.contains("PC ·") {
        MUTED
    } else {
        C::from_rgb(169, 195, 212)
    }
}
// Pill tag: kind 0 = green, 1 = gray, 2 = warn.
fn tag(ui: &mut e::Ui, text: &str, kind: u8) {
    let text = tr(text);
    let (fill, fg) = match kind {
        0 => (GREEN_DARK, GREEN),
        2 => (C::from_rgb(58, 47, 20), AMBER),
        _ => (BTN, C::from_rgb(185, 205, 216)),
    };
    let width = ui
        .painter()
        .layout_no_wrap(text.to_owned(), FontId::proportional(13.), fg)
        .size()
        .x
        + 20.;
    let (rect, _) = ui.allocate_exact_size(vec2(width, 26.), e::Sense::hover());
    let painter = ui.painter_at(rect);
    painter.rect_filled(rect, 11., fill);
    painter.text(
        rect.center() + vec2(0., text_dy(13.)),
        Align2::CENTER_CENTER,
        text,
        FontId::proportional(13.),
        fg,
    );
}
// Step dots: state 0 off, 1 current, 2 done, 3 failed, 4 plain, 5 dash.
fn dots(ui: &mut e::Ui, items: &[(u8, &str)]) {
    let col = (ui.available_width() - GAP * (items.len() - 1) as f32) / items.len() as f32;
    ui.horizontal(|ui| {
        for (i, (state, text)) in items.iter().enumerate() {
            ui.vertical(|ui| {
                ui.set_width(col);
                let (rect, _) = ui.allocate_exact_size(vec2(col, 36.), e::Sense::hover());
                let centre = rect.center();
                let (fill, fg) = match state {
                    1 => (GREEN, DARK_FG),
                    2 | 4 => (GREEN_DARK, GREEN),
                    3 => (C::from_rgb(58, 47, 20), AMBER),
                    _ => (C::from_rgb(34, 56, 76), FAINT),
                };
                let painter = ui.painter_at(rect);
                painter.circle_filled(centre, 18., fill);
                if *state == 2 {
                    painter.line_segment(
                        [centre + vec2(-7., 0.), centre + vec2(-2., 5.)],
                        Stroke::new(2.6_f32, fg),
                    );
                    painter.line_segment(
                        [centre + vec2(-2., 5.), centre + vec2(8., -5.)],
                        Stroke::new(2.6_f32, fg),
                    );
                } else {
                    let mark = match state {
                        3 => "!".to_owned(),
                        5 => "–".to_owned(),
                        _ => format!("{}", i + 1),
                    };
                    painter.text(
                        centre + vec2(0., text_dy(16.)),
                        Align2::CENTER_CENTER,
                        mark,
                        FontId::proportional(16.),
                        fg,
                    );
                }
                let color = match state {
                    1 => TEXT,
                    2 => GREEN,
                    3 => AMBER,
                    _ => C::from_rgb(185, 205, 216),
                };
                ui.vertical_centered(|ui| {
                    ui.label(T::new(tr(text)).size(13.).color(color));
                });
            });
        }
    });
}
fn num_card(ui: &mut e::Ui, mark: &str, warn: bool, title: &str, body: &str, guide_link: bool) {
    card(ui, |ui| {
        ui.horizontal(|ui| {
            let (rect, _) = ui.allocate_exact_size(vec2(38., 38.), e::Sense::hover());
            let painter = ui.painter_at(rect);
            painter.circle_filled(
                rect.center(),
                19.,
                if warn {
                    C::from_rgb(58, 47, 20)
                } else {
                    GREEN_DARK
                },
            );
            painter.text(
                rect.center() + vec2(0., text_dy(17.)),
                Align2::CENTER_CENTER,
                mark,
                FontId::proportional(17.),
                if warn { AMBER } else { GREEN },
            );
            ui.vertical(|ui| {
                ui.set_width(ui.available_width());
                if guide_link {
                    ui.horizontal_wrapped(|ui| {
                        label_bold(ui, title, 16., TEXT);
                        if ui
                            .link(T::new(tr("打开头显 SSH 教程 ↗")).color(GREEN).size(15.))
                            .clicked()
                        {
                            ui.ctx().open_url(e::OpenUrl::new_tab(headset::GUIDE));
                        }
                    });
                } else {
                    label_bold(ui, title, 16., TEXT);
                }
                label(ui, body, 13., MUTED);
            });
        });
    });
}
fn progress_bar(ui: &mut e::Ui, frac: f32) {
    let width = ui.available_width();
    let (rect, _) = ui.allocate_exact_size(vec2(width, 12.), e::Sense::hover());
    let painter = ui.painter_at(rect);
    painter.rect_filled(rect, 6., C::from_rgb(34, 56, 76));
    let frac = frac.clamp(0., 1.);
    if frac > 0. {
        let filled = e::Rect::from_min_size(rect.min, vec2(rect.width() * frac, 12.));
        painter.rect_filled(
            filled,
            e::CornerRadius {
                nw: 6,
                sw: 6,
                ne: if frac > 0.98 { 6 } else { 0 },
                se: if frac > 0.98 { 6 } else { 0 },
            },
            GREEN,
        );
    }
}
fn logo(ui: &mut e::Ui) {
    let (r, _) = ui.allocate_exact_size(vec2(46., 46.), e::Sense::hover());
    let p = ui.painter();
    p.rect_filled(r, 12., GREEN);
    for (i, height) in [14., 24., 18., 28.].into_iter().enumerate() {
        let x = r.left() + 13. + i as f32 * 8.;
        let cy = r.center().y;
        p.line_segment(
            [pos2(x, cy - height / 2.), pos2(x, cy + height / 2.)],
            Stroke::new(4_f32, DARK_FG),
        );
    }
}
fn station(ui: &mut e::Ui, monitor: &Monitor) {
    let (r, _) = ui.allocate_exact_size(vec2(ui.available_width(), 74.), e::Sense::hover());
    let p = ui.painter();
    let cy = r.top() + 20.;
    let w = r.width();
    let nodes = [
        (0.10, "SteamVR", monitor.running),
        (0.37, "Steam Link", monitor.link),
        (0.64, "左手", monitor.hands & 1 != 0),
        (0.90, "右手", monitor.hands & 2 != 0),
    ];
    for i in 1..4 {
        let x = r.left() + w * nodes[i - 1].0;
        let end = r.left() + w * nodes[i].0;
        p.line_segment(
            [pos2(x + 22., cy), pos2(end - 22., cy)],
            Stroke::new(
                2.0_f32,
                if nodes[i].2 && nodes[i - 1].2 {
                    GREEN
                } else {
                    EDGE
                },
            ),
        );
    }
    for (i, (f, name, on)) in nodes.iter().enumerate() {
        let x = r.left() + w * f;
        let c = if *on { GREEN } else { MUTED };
        let centre = pos2(x, cy);
        p.circle_filled(
            centre,
            18.,
            if *on { GREEN_DARK } else { C::from_rgb(34, 56, 76) },
        );
        if *on {
            p.line_segment(
                [centre + vec2(-7., 0.), centre + vec2(-2., 5.)],
                Stroke::new(2.6_f32, c),
            );
            p.line_segment(
                [centre + vec2(-2., 5.), centre + vec2(8., -5.)],
                Stroke::new(2.6_f32, c),
            );
        } else {
            p.text(
                centre + vec2(0., text_dy(14.)),
                Align2::CENTER_CENTER,
                format!("{}", i + 1),
                FontId::proportional(14.),
                FAINT,
            );
        }
        p.text(
            pos2(x, cy + 36. + text_dy(13.)),
            Align2::CENTER_CENTER,
            if i >= 2 {
                format!("{} {}", tr(name), hz_text(monitor.hand_hz[i - 2]))
            } else {
                tr(name).to_owned()
            },
            FontId::proportional(13.),
            if *on { GREEN } else { C::from_rgb(185, 205, 216) },
        );
    }
}
fn paired_address(peer: &serde_json::Value) -> Option<Ipv4Addr> {
    pairing::valid_id(peer["id"].as_str()?).then_some(())?;
    host(peer["host"].as_str()?)
}
fn install_label(driver: bool, state: pc_manage::State, version: Option<&str>) -> &'static str {
    if driver
        && !matches!(state, pc_manage::State::Missing | pc_manage::State::Cleanup)
        && !matches!(version, None | Some("none" | "unknown" | ""))
    {
        "一键升级"
    } else {
        "一并安装驱动（Steam Frame／PC）"
    }
}

// Keep read-only startup work separate from the foreground installer.
// Dropping the receiver discards late events when the user switches devices.
struct Reconnect {
    ip: Ipv4Addr,
    rx: Option<Receiver<headset::Event>>,
    next: Instant,
    attempts: usize,
}
impl Reconnect {
    fn new(ip: Ipv4Addr) -> Self {
        Self {
            ip,
            rx: None,
            next: Instant::now(),
            attempts: 0,
        }
    }
    fn begin(&mut self) {
        let ip = self.ip;
        let (tx, rx) = mpsc::channel();
        self.rx = Some(rx);
        self.attempts += 1;
        thread::spawn(move || {
            let login = headset::Login {
                ip,
                pw: credentials::Secret::default(),
                save: false,
                use_saved: true,
                verified_fingerprint: None,
                reconfirm_fingerprint: false,
            };
            let result = headset::run("query", login, &tx);
            let _ = tx.send(headset::Event::Done(result));
        });
    }
    fn retry(&mut self, error: &str) -> bool {
        // Bounded auto-retry for transient failures (unreachable, driver
        // check). A rejected password or fingerprint must not loop.
        if matches!(error, headset::AUTH | headset::TRUST | headset::CANCELLED)
            || self.attempts >= 3
        {
            return false;
        }
        self.rx = None;
        self.next = Instant::now() + Duration::from_secs(if self.attempts == 1 { 10 } else { 30 });
        true
    }
}
#[derive(Clone, Copy, PartialEq)]
enum ConnState {
    Unknown,
    Checking,
    Connected,
    Offline,
    Auth,
    Trust,
    DriverFail,
}
struct Desk {
    update_check: Option<Receiver<Result<Option<String>, ()>>>,
    available: Option<String>,
    owners: Vec<String>,
    candidates: Vec<String>,
    reconnect: Option<Reconnect>,
    page: usize,
    address: String,
    scan: Option<Receiver<discovery::Hits>>,
    results: Option<discovery::Hits>,
    // Several detected candidates awaiting a choice in the popup.
    // Cancelling clears only this; the scan results stay, so the
    // auto-detect button does not immediately scan again.
    ip_choice: Option<discovery::Hits>,
    monitor: Monitor,
    counters: SubmissionCounters,
    pc_cache: pc_manage::Cache,
    pc_state: pc_manage::State,
    local_busy: bool,
    next: Instant,
    notice: Option<(String, C, Instant)>,
    busy: Option<Receiver<headset::Event>>,
    copy_pending: Option<Receiver<String>>,
    password: credentials::Secret,
    identity: Option<Ipv4Addr>,
    save: bool,
    stored: bool,
    headset_version: Option<String>,
    pc_runtime: String,
    frame_runtime: Option<(String, String)>,
    disabled: bool,
    log: VecDeque<String>,
    opened: Instant,
    restart: Option<(bool, bool, mpsc::Sender<bool>)>,
    guide: bool,
    password_stage: bool,
    connect_error: bool,
    setup_done: bool,
    setup_error: Option<&'static str>,
    setup_message: Option<&'static str>,
    // Saved-login failure (AUTH / fingerprint mismatch) awaiting recovery:
    // entering a new password or deleting the saved credential.
    login_error: Option<&'static str>,
    // Connected (or login attempted) but the driver version query failed.
    driver_check_failed: bool,
    // One explicit retry with the saved password, bypassing the
    // saved-login-failure guard in start_inner exactly once.
    allow_saved_retry: bool,
    // Staged fingerprint recovery requested from the mismatch screen:
    // re-fetch and re-confirm the fingerprint, replace the saved pin,
    // then authenticate with the saved password.
    retrust: bool,
    // After deleting the saved credential, go to password re-entry.
    reenter_after_forget: bool,
    // Fingerprint verified by probe/login for one address this session.
    verified: Option<(Ipv4Addr, String)>,
    password_hint: bool,
    checked: bool,
    last_address: String,
    busy_action: Option<&'static str>,
    pending: Option<&'static str>,
    stage: usize,
    confirm: Option<&'static str>,
    preview: Option<PathBuf>,
    frames: usize,
}
fn operation(a: &str) -> &'static str {
    match a {
        "install" => "一键安装",
        "enable" => "一键启用",
        "disable" => "一键禁用",
        "uninstall" => "一键卸载",
        "frame_install" => "安装或更新头显驱动／软件",
        "frame_remove" => "卸载头显驱动／软件",
        "pc_install" => "安装或更新电脑驱动",
        "pc_remove" => "卸载电脑驱动",
        "forget" => "忘记凭据",
        "probe" => "连接头显",
        "frame_disable" => "仅禁用 HMD 驱动",
        "frame_enable" => "仅启用 HMD 驱动",
        "pc_disable" => "仅禁用 PC 驱动",
        "pc_enable" => "仅启用 PC 驱动",
        _ => "查询版本",
    }
}
impl Desk {
    fn action_label(&self, action: &str) -> &'static str {
        if action == "install" {
            install_label(
                self.monitor.driver,
                self.pc_state,
                self.headset_version.as_deref(),
            )
        } else {
            operation(action)
        }
    }
    fn restore_pair(&mut self) {
        if self.preview.is_some() || !self.monitor.paired {
            return;
        }
        let Some(ip) = pairing::load().ok().and_then(|p| paired_address(&p)) else {
            return;
        };
        self.address = ip.to_string();
        self.last_address = ip.to_string();
        self.identity_changed();
        if self.stored {
            self.reconnect = Some(Reconnect::new(ip));
        } else {
            self.record("已填入上次配对地址。保存凭据后，下次打开会自动查询版本。");
        }
    }
    fn reconnect_tick(&mut self) {
        use headset::Event;
        if self.preview.is_some() {
            // Preview states are static; never touch the network.
            return;
        }
        let Some(mut job) = self.reconnect.take() else {
            return;
        };
        if self.identity != Some(job.ip)
            || !self.monitor.paired
            || !self.save
            || !self.stored
            || !self.password.is_empty()
        {
            return;
        }
        if self.busy.is_some() || self.confirm.is_some() {
            // Transient: another operation or a confirmation dialog is in
            // the way. Keep the job so auto-reconnect resumes afterwards
            // instead of being silently dropped.
            self.reconnect = Some(job);
            return;
        }
        if job.rx.is_none() && Instant::now() >= job.next {
            self.record("正在自动连接上次配对的头显…");
            job.begin();
        }
        while let Some(rx) = &job.rx {
            match rx.try_recv() {
                Ok(Event::Step(s)) => self.record(s),
                Ok(Event::Fingerprint(fp)) => self.verified = Some((job.ip, fp)),
                Ok(Event::Restart { decision, .. }) => {
                    let _ = decision.send(false);
                    return;
                }
                Ok(Event::Detail(s)) => self.record(&s),
                Ok(Event::Owner(s)) => self.owner_notice(s),
                Ok(Event::Candidate(s)) => self.candidate_notice(s),
                Ok(Event::Runtime(v, os)) => self.set_runtime(v, os),
                Ok(Event::Version(v, disabled)) => self.set_version(v, disabled),
                Ok(Event::Done(Ok(s))) => {
                    self.login_error = None;
                    self.connect_error = false;
                    self.driver_check_failed = false;
                    self.checked = true;
                    self.record(s);
                    return;
                }
                Ok(Event::Done(Err(e))) => {
                    if matches!(e, headset::AUTH | headset::TRUST) {
                        // Saved login no longer works: surface recovery
                        // (new password / forget) instead of retrying it.
                        if e == headset::TRUST {
                            // The host key no longer matches what was
                            // verified; keeping it would pin every retry
                            // to the old key and block re-confirmation.
                            self.verified = None;
                        }
                        self.login_error = Some(e);
                        if e == headset::AUTH {
                            self.save = true;
                        }
                        self.headset_version = None;
                        self.frame_runtime = None;
                        self.checked = false;
                    } else if e == headset::CONNECT {
                        self.connect_error = true;
                    } else if e != headset::CANCELLED {
                        self.driver_check_failed = true;
                    }
                    self.record(e);
                    if !job.retry(e) {
                        self.note(e, AMBER);
                        return;
                    }
                    self.record("头显暂未连接，稍后自动重试。");
                    break;
                }
                Err(mpsc::TryRecvError::Empty) => break,
                Err(mpsc::TryRecvError::Disconnected) => {
                    self.record("操作已停止，请重试。");
                    return;
                }
            }
        }
        self.reconnect = Some(job);
    }
    fn candidate_notice(&mut self, s: String) {
        if !self.candidates.contains(&s) {
            self.record(&format!("{}  {s}", tr("可能相关的驱动，尚未确认冲突。")));
            self.candidates.push(s);
        }
    }
    fn owner_notice(&mut self, s: String) {
        if !self.owners.contains(&s) {
            self.record(&s);
            self.owners.push(s);
        }
    }
    fn set_runtime(&mut self, v: String, os: String) {
        let next = (v, os);
        if self.frame_runtime.as_ref() != Some(&next) {
            self.record(&format!("Frame · SteamVR {} · SteamOS {}", next.0, next.1));
        }
        self.frame_runtime = Some(next);
    }
    fn versions(&self) -> String {
        let (frame, os) = self
            .frame_runtime
            .as_ref()
            .map_or(("—", "—"), |(vr, os)| (vr.as_str(), os.as_str()));
        format!(
            "PC SteamVR {}  |  Frame SteamVR {frame}  |  SteamOS {os}",
            self.pc_runtime
        )
    }
    fn set_version(&mut self, v: String, disabled: bool) {
        self.disabled = disabled;
        self.record(&format!("Frame · Finger Tuning {v}"));
        self.headset_version = Some(v);
    }
    fn discover(&mut self) {
        if self.scan.is_some() || self.preview.is_some() || self.busy.is_some() {
            return;
        }
        let (tx, rx) = mpsc::channel();
        self.scan = Some(rx);
        self.results = None;
        self.ip_choice = None;
        thread::spawn(move || {
            let _ = tx.send(discovery::scan());
        });
    }
    fn scan_tick(&mut self) {
        let Some(rx) = self.scan.as_ref() else { return };
        let hits = match rx.try_recv() {
            Ok(h) => h,
            Err(mpsc::TryRecvError::Empty) => return,
            Err(_) => Vec::new(),
        };
        // A single detected candidate overwrites the input field, even
        // over a typed or previously paired address. With several
        // candidates a popup asks which one to use; choosing one
        // overwrites the field, cancelling leaves it unchanged.
        if self.busy.is_none() && hits.len() == 1 {
            self.address = hits[0].0.to_string();
            self.identity_changed();
        }
        if hits.len() > 1 {
            self.ip_choice = Some(hits.clone());
        }
        self.record(if hits.is_empty() {
            "未发现头显，可手动输入 IP。"
        } else {
            "已找到候选地址，请核对头显。"
        });
        self.results = Some(hits);
        self.scan = None;
    }

    fn note(&mut self, s: impl Into<String>, c: C) {
        self.notice = Some((s.into(), c, Instant::now() + Duration::from_secs(7)));
    }
    fn record(&mut self, text: &str) {
        let seconds = self.opened.elapsed().as_secs();
        if self.log.len() >= 500 {
            self.log.pop_front();
        }
        self.log.push_back(format!(
            "+{:02}:{:02}   {}",
            seconds / 60,
            seconds % 60,
            tr(text)
        ));
    }
    fn identity_changed(&mut self) {
        let ip = address(&self.address).ok();
        if ip == self.identity {
            return;
        }
        self.reconnect = None;
        self.identity = ip;
        self.owners.clear();
        self.candidates.clear();
        self.password = credentials::Secret::default();
        self.password_hint = false;
        self.headset_version = None;
        self.frame_runtime = None;
        self.disabled = false;
        // Nothing confirmed for the old address may carry over.
        self.checked = false;
        self.password_stage = false;
        self.pending = None;
        self.setup_done = false;
        self.setup_error = None;
        self.setup_message = None;
        self.login_error = None;
        self.driver_check_failed = false;
        self.allow_saved_retry = false;
        self.retrust = false;
        self.reenter_after_forget = false;
        self.verified = None;
        self.stored = self.preview.is_none()
            && ip.is_some_and(|v| credentials::exists(&credentials::target(headset::USER, v)));
        self.save = self.stored;
    }
    fn start(&mut self, action: &'static str) {
        if action != "forget" {
            self.pending = None;
        }
        self.start_inner(action);
    }
    fn start_inner(&mut self, action: &'static str) {
        if self.busy.is_some() || self.preview.is_some() {
            return;
        }
        if action == "install" {
            self.setup_done = false;
            self.setup_error = None;
            self.setup_message = None;
        }
        if action == "query" {
            self.checked = false;
        }
        self.pc_runtime = logged_steamvr_version();
        if matches!(action, "query" | "install" | "frame_install" | "enable") {
            self.frame_runtime = None;
        }
        if matches!(action, "query" | "install" | "frame_install" | "pc_install") {
            self.owners.clear();
            self.candidates.clear();
        }
        if matches!(action, "pc_install" | "pc_remove" | "pc_disable" | "pc_enable") {
            if action == "pc_remove" && self.confirm != Some(action) {
                self.confirm = Some(action);
                return;
            }
            self.confirm = None;
            let (tx, rx) = mpsc::channel();
            self.busy = Some(rx);
            self.busy_action = Some(action);
            self.local_busy = true;
            self.record(operation(action));
            self.note(operation(action), AMBER);
            thread::spawn(move || {
                let result = match action {
                    "pc_disable" => autostart::manifest("disable")
                        .map(|_| "自动同步已暂停，已保留配对。")
                        .map_err(|_| "电脑驱动更新失败。请退出游戏并检查 SteamVR 状态。"),
                    "pc_enable" => autostart::manifest("enable")
                        .map(|_| "自动同步已开启。")
                        .map_err(|_| "电脑驱动更新失败。请退出游戏并检查 SteamVR 状态。"),
                    _ => pc_manage::run(action == "pc_remove", &tx),
                };
                let _ = tx.send(headset::Event::Done(result));
            });
            return;
        }
        self.reconnect = None;
        self.identity_changed();
        let Some(ip) = self.identity else {
            self.allow_saved_retry = false;
            self.retrust = false;
            self.record(headset::INVALID);
            self.note(headset::INVALID, AMBER);
            return;
        };
        // Peeked, not taken: a confirmation dialog (uninstall etc.)
        // re-enters start_inner afterwards and must still see the
        // one explicit saved-login retry. Cleared when the login is
        // actually built below.
        let allow_saved_retry = self.allow_saved_retry;
        if self.login_error.is_some()
            && self.stored
            && self.password.is_empty()
            && action != "forget"
            && !allow_saved_retry
            && !self.monitor.paired
        {
            // The saved login already failed; retrying it would loop.
            // Go to the password page, where a new password can replace it
            // or the saved credential (and its fingerprint pin) be deleted.
            self.pending = Some(if action == "probe" { "query" } else { action });
            self.password_stage = true;
            self.connect_error = false;
            return;
        }
        if !matches!(action, "forget" | "probe") && self.password.is_empty()
            && !(self.stored && self.save)
        {
            // Connect and verify the fingerprint first; the password is
            // asked for afterwards on its own screen.
            self.pending = Some(action);
            self.start_inner("probe");
            return;
        }
        if matches!(action, "uninstall" | "frame_remove" | "forget") && self.confirm != Some(action)
        {
            self.confirm = Some(action);
            return;
        }
        self.confirm = None;
        if action == "forget" {
            if credentials::forget(&credentials::target(headset::USER, ip)).is_ok() {
                self.save = false;
                self.stored = false;
                self.login_error = None;
                // The saved pin is gone; the session-verified fingerprint
                // must go too, or the next probe would silently pin the
                // old host key instead of asking for confirmation again.
                self.verified = None;
                self.password_hint = false;
                self.password = credentials::Secret::default();
                if std::mem::take(&mut self.reenter_after_forget) {
                    // Recovery flow: delete, then immediately re-enter.
                    if self.pending.is_none() {
                        self.pending = Some("query");
                    }
                    self.password_stage = true;
                    self.connect_error = false;
                    self.save = true;
                }
                self.record("已忘记此地址的凭据。");
                self.note("已忘记此地址的凭据。", GREEN);
            } else {
                self.reenter_after_forget = false;
                self.record("无法访问 Windows 凭据管理器。");
                self.note("无法访问 Windows 凭据管理器。", RED);
            }
            return;
        }
        self.allow_saved_retry = false;
        let login = headset::Login {
            ip,
            pw: std::mem::take(&mut self.password),
            save: self.save,
            use_saved: self.save && self.stored,
            verified_fingerprint: self
                .verified
                .as_ref()
                .filter(|(addr, _)| *addr == ip)
                .map(|(_, fp)| fp.clone()),
            reconfirm_fingerprint: std::mem::take(&mut self.retrust),
        };
        let (tx, rx) = mpsc::channel();
        self.busy = Some(rx);
        self.busy_action = Some(action);
        self.connect_error = false;
        if action == "install" {
            self.setup_done = false;
            self.setup_error = None;
            self.setup_message = None;
            self.stage = 0;
        }
        let label = self.action_label(action);
        self.record(label);
        self.note(label, AMBER);
        thread::spawn(move || {
            let result = headset::run(action, login, &tx);
            let _ = tx.send(headset::Event::Done(result));
        });
    }
    fn tick(&mut self) {
        if let Some(rx) = &self.update_check {
            match rx.try_recv() {
                Err(mpsc::TryRecvError::Empty) => {}
                result => {
                    self.update_check = None;
                    match result {
                        Ok(Ok(v)) => {
                            self.available = v;
                            self.record(if self.available.is_some() {
                                "GitHub 有新版本可下载。"
                            } else {
                                "已检查 GitHub，暂无更新。"
                            });
                        }
                        _ => self.record("暂时无法检查 GitHub 更新。"),
                    }
                }
            }
        }
        if self.page == 0
            && self.results.is_none()
            && self.scan.is_none()
            && self.address.is_empty()
        {
            self.discover();
        }
        self.scan_tick();
        self.identity_changed();
        self.reconnect_tick();
        while let Some(rx) = self.busy.as_ref() {
            use headset::Event;
            let event = match rx.try_recv() {
                Ok(v) => v,
                Err(mpsc::TryRecvError::Empty) => break,
                Err(_) => Event::Done(Err("操作已停止，请重试。")),
            };
            match event {
                Event::Restart {
                    streaming,
                    blocked,
                    decision,
                } => {
                    // Stage 3 (index 2): restart confirmation is current
                    // while the modal waits for the user's decision.
                    self.stage = self.stage.max(2);
                    self.record("等待确认重启头显 SteamVR。");
                    self.restart = Some((streaming, blocked, decision));
                }
                Event::Fingerprint(fp) => {
                    if let Some(ip) = self.identity {
                        self.verified = Some((ip, fp));
                    }
                }
                Event::Detail(s) => self.record(&s),
                Event::Owner(s) => self.owner_notice(s),
                Event::Candidate(s) => self.candidate_notice(s),
                Event::Step(t) => {
                    // Install stages in the order headset::work emits
                    // them. The PC SteamVR check runs after the restart
                    // confirmation and before the headset install, so it
                    // belongs to stage 3 (index 2), never stage 5. The
                    // stage only ever moves forward.
                    let mapped = match t {
                        "正在连接头显并校验指纹…" => 0,
                        "正在检查头显安装和串流状态…" => 1,
                        "正在检查电脑 SteamVR…"
                        | "电脑 SteamVR 正在运行，安装完成后请重启。"
                        | "电脑 SteamVR 已关闭，将直接安装并登记自动启动。" => 2,
                        "正在安装头显驱动，完成后将自动重启头显 SteamVR…"
                        | "发现已有插件，正在清理旧驱动和面板并重新安装…"
                        | "头显 SteamVR 已重启并通过验证。"
                        | "头显驱动已启用。"
                        | "头显已是当前版本，已跳过安装。" => 3,
                        "正在安装电脑驱动并配对…" => 4,
                        "正在注册后台自动同步…" => 5,
                        _ => self.stage,
                    };
                    self.stage = self.stage.max(mapped);
                    self.record(t);
                    self.note(t, AMBER);
                }
                Event::Runtime(v, os) => self.set_runtime(v, os),
                Event::Version(v, disabled) => self.set_version(v, disabled),
                Event::Done(result) => {
                    self.busy = None;
                    let done_action = self.busy_action.take();
                    let headset_action =
                        done_action.is_some_and(|a| !a.starts_with("pc_"));
                    let pending_install =
                        done_action == Some("probe") && self.pending == Some("install");
                    if result.is_ok() {
                        self.password_stage = done_action == Some("probe");
                        if headset_action {
                            self.connect_error = false;
                            self.driver_check_failed = false;
                            if done_action != Some("probe") {
                                self.login_error = None;
                            }
                            if done_action == Some("uninstall") {
                                // Uninstall deletes the saved credential
                                // and its pin; drop the verified copy too
                                // so the next connection re-confirms.
                                self.verified = None;
                            }
                        }
                        if matches!(done_action, Some("query" | "install")) {
                            self.checked = true;
                        }
                        if done_action == Some("install") {
                            self.setup_done = true;
                            self.setup_error = None;
                            self.setup_message = result.ok();
                            self.stage = 6;
                        }
                    } else {
                        let error = result.as_ref().err().copied().unwrap_or("");
                        if done_action == Some("install") || pending_install {
                            self.setup_done = false;
                            self.setup_error = Some(error);
                        }
                        if headset_action {
                            self.connect_error = error == headset::CONNECT;
                            if matches!(done_action, Some("query" | "install")) {
                                self.checked = false;
                            }
                            if done_action == Some("query")
                                && !matches!(
                                    error,
                                    headset::CONNECT
                                        | headset::AUTH
                                        | headset::TRUST
                                        | headset::CANCELLED
                                )
                            {
                                self.driver_check_failed = true;
                            }
                            if matches!(
                                error,
                                headset::CONNECT | headset::AUTH | headset::TRUST
                            ) {
                                // Nothing about this address is confirmed now.
                                self.headset_version = None;
                                self.frame_runtime = None;
                                self.checked = false;
                            }
                            if error == headset::CONNECT && !self.address.is_empty() {
                                self.last_address = self.address.clone();
                            }
                            if matches!(error, headset::AUTH | headset::TRUST) {
                                if error == headset::TRUST {
                                    // Host key changed or confirmation was
                                    // declined: forget the verified copy
                                    // so a retry can ask again instead of
                                    // pinning the old key forever.
                                    self.verified = None;
                                }
                                self.login_error = Some(error);
                                if error == headset::AUTH {
                                    // Let a typed password replace the saved one.
                                    self.save = true;
                                }
                                if self.monitor.paired && self.stored {
                                    // Already paired: stay on Home; the
                                    // connection banner offers retry with
                                    // the same password or delete-and-
                                    // re-enter. No separate error screen.
                                    if done_action != Some("probe") {
                                        self.pending = done_action;
                                    }
                                    self.password_stage = false;
                                } else if error == headset::AUTH || self.stored {
                                    // Recovery page: new password, or delete
                                    // the saved credential and its pin.
                                    if done_action != Some("probe") {
                                        self.pending = done_action;
                                    }
                                    self.password_stage = true;
                                } else {
                                    // Fingerprint confirmation was declined
                                    // with no saved login: back home to retry.
                                    self.pending = None;
                                    self.password_stage = false;
                                }
                            } else {
                                self.pending = None;
                                self.password_stage = false;
                            }
                        }
                    }
                    if result.is_err()
                        && done_action == Some("query")
                        && self.monitor.paired
                        && self.stored
                        && self.save
                        && self.login_error.is_none()
                        && self.identity.is_some()
                    {
                        // Manual retry failed while paired: keep Home and
                        // auto-retry in the background (banner says so).
                        if let Some(ip) = self.identity {
                            let mut job = Reconnect::new(ip);
                            job.attempts = 1;
                            job.next = Instant::now() + Duration::from_secs(10);
                            self.reconnect = Some(job);
                        }
                    }
                    self.next = Instant::now();
                    self.pc_cache = pc_manage::Cache::default();
                    if !self.local_busy {
                        self.stored = self.identity.is_some_and(|ip| {
                            credentials::exists(&credentials::target(headset::USER, ip))
                        });
                        if !self.stored && self.headset_version.as_deref() == Some("none") {
                            self.save = false;
                        }
                    }
                    self.local_busy = false;
                    let ok = result.is_ok();
                    let t = match result {
                        Ok(t) | Err(t) => t,
                    };
                    self.record(t);
                    if ok
                        && matches!(
                            t,
                            headset::RESTART
                                | headset::PENDING
                                | headset::PENDING_RESTART
                                | pc_manage::LOCKED
                                | pc_manage::REMOVED_LIVE
                        )
                    {
                        self.notice =
                            Some((t.into(), AMBER, Instant::now() + Duration::from_secs(60)));
                    } else {
                        self.note(t, if ok { GREEN } else { RED });
                    }
                }
            }
        }
        if self.preview.is_none() && Instant::now() >= self.next {
            self.next = Instant::now() + Duration::from_millis(200);
            if let Ok(root) = pc_dir() {
                let m = Monitor::read(&root, &mut self.counters);
                self.pc_state = self.pc_cache.read(&root, m.running);
                if self.busy.is_none() && m.hands != self.monitor.hands && m.hands == 3 {
                    self.note("左右手已就绪，正在同步手骨。", GREEN)
                }
                self.monitor = m;
            }
        }
    }
    fn guide_page(&mut self, ui: &mut e::Ui) {
        // Only reached from "设置方法" on the connection card. The Valve
        // guide link lives on this screen only.
        card(ui, |ui| {
            label(ui, "请在头显上启用 SSH", 30., GREEN);
            label(ui, "安装前，请先让头显可以使用 SSH。完成后在下一步输入地址和密码。", 13., MUTED);
            dots(ui, &[(1, "启用 SSH"), (0, "地址与密码输入"), (0, "安装"), (0, "校准")]);
        });
        num_card(ui, "1", false, "将电脑和 Frame 连接到同一局域网",
            "请将此电脑和 Frame 连接到同一可信局域网。", false);
        num_card(ui, "2", false, "启用开发者模式",
            "请在头显的「Steam 设置 ＞ 系统 ＞ 启用开发者模式」中开启。这样即可使用 SSH。", true);
        num_card(ui, "3", false, "设置 steamos 用户密码",
            "请为头显的 steamos 用户设置密码。下一步输入。", false);
        num_card(ui, "4", false, "确认 IP 地址",
            "地址可在下一步从候选选择或手动输入。", false);
        note_box(ui, false, |ui| {
            label(ui, "电脑端 SteamVR 可保持关闭。若已启动，安装后请重启电脑端 SteamVR。", 13., TEXT);
        });
        if button_main(ui, "前往地址输入", None, ui.available_width()) {
            self.guide = false;
        }
    }
    fn password_page(&mut self, ui: &mut e::Ui) {
        // While the saved fingerprint pin does not match, password entry
        // is disabled: recovery re-fetches and re-confirms the
        // fingerprint first (recovery_buttons below).
        let pin_blocked = self.login_error == Some(headset::TRUST) && self.stored;
        card(ui, |ui| {
            if self.login_error.is_some() {
                label(ui, "重新登录头显", 30., AMBER);
                label(
                    ui,
                    if pin_blocked {
                        "主机 fingerprint 与保存记录不一致。请选择「重新获取 fingerprint」，确认显示的 fingerprint 是自己的头显后再继续。"
                    } else {
                        "保存的密码无法登录。可以用相同密码重试，或删除凭据并重新输入。"
                    },
                    13.,
                    MUTED,
                );
            } else {
                label(ui, "已连接头显。", 30., GREEN);
                label(
                    ui,
                    &tr("已确认 {} 的 SSH fingerprint。请输入头显上设置的用户密码。")
                        .replace("{}", &self.address),
                    13.,
                    MUTED,
                );
            }
            dots(ui, &[(2, "头显已连接"), (3, "SSH 登录"), (5, "驱动确认"), (5, "配对")]);
        });
        card(ui, |ui| {
            label_bold(ui, "头显 SSH 密码", 16., TEXT);
            label(ui, "用户密码（steamos）", 12.5, MUTED);
            let width = ui.available_width();
            let mut input = e::TextEdit::singleline(&mut *self.password)
                .password(true)
                .id_salt("headset-password")
                .char_limit(512)
                .desired_width(width - 2. * INPUT_MARGIN as f32)
                .font(FontId::proportional(17.))
                .margin(e::Margin::symmetric(INPUT_MARGIN, 12))
                .hint_text(tr("头显 SSH 密码"))
                .show(ui);
            input.state.clear_undoer();
            input.state.store(ui.ctx(), input.response.id);
            if !self.password.is_empty() {
                self.password_hint = false;
            }
            if self.password_hint {
                label(ui, "请输入头显 SSH 密码。", 13., AMBER);
            }
            save_toggle(ui, &mut self.save, ui.available_width())
                .on_hover_text(tr("登录成功后仅保存在此 Windows 账户。"));
            label(ui, "不保存时下次需重新输入。", 13., MUTED);
            ui.horizontal(|ui| {
                let width = ui.available_width();
                let (main_w, side_w) = if self.stored && self.login_error.is_none() {
                    ((width - 2. * GAP) / 2., (width - 2. * GAP) / 4.)
                } else {
                    ((width - GAP) * 2. / 3., (width - GAP) / 3.)
                };
                let login = ui
                    .add_enabled_ui(!pin_blocked, |ui| button_h(ui, "登录并继续", main_w, BTN_H, true))
                    .inner;
                if login {
                    if self.password.is_empty() {
                        // Explain instead of looping back through probe.
                        self.password_hint = true;
                    } else {
                        let action = self.pending.take().unwrap_or("query");
                        self.password_stage = false;
                        self.start(action);
                    }
                }
                if button(ui, "返回", side_w, false) {
                    self.password_stage = false;
                    self.pending = None;
                    self.password_hint = false;
                    // Do not keep a typed password around after leaving.
                    self.password = credentials::Secret::default();
                    if !self.stored {
                        self.login_error = None;
                    }
                }
                if self.stored
                    && self.login_error.is_none()
                    && button_danger(ui, "忘记凭据", side_w)
                {
                    self.start("forget");
                }
            });
            if let Some(error) = self.login_error.filter(|_| self.stored) {
                if let Some(a) = self.recovery_buttons(ui, error) {
                    self.start(a);
                }
            }
        });
    }
    fn setup_card(&mut self, ui: &mut e::Ui) {
        if self.busy_action == Some("install") {
            // Stage 3 (index 2) covers both the restart confirmation and
            // the PC SteamVR check that follows it (and runs alone when
            // the headset is already current); only claim a dialog is
            // waiting while the restart modal is actually open.
            let restart_waiting = self.restart.is_some();
            card(ui, |ui| {
                label(ui, "安装中…", 30., GREEN);
                label(ui, "正在将驱动安装到头显和此电脑。已是最新版本的部分会被跳过。", 13., MUTED);
                dots(ui, &[(2, "启用 SSH"), (2, "地址与密码输入"), (1, "安装"), (0, "校准")]);
                // Half a stage for the one in progress, so the bar is
                // never 0% while work is running nor 100% before it ends.
                progress_bar(ui, (self.stage as f32 + 0.5) / 6.);
                label(ui, "下方显示正在进行的步骤。", 13., MUTED);
                for (i, stage) in [
                    "1. 连接并验证主机 fingerprint",
                    "2. 检查安装和串流状态",
                    "3. 确认重启",
                    "4. 安装头显驱动／软件并重启验证 SteamVR",
                    "5. 安装 PC 驱动并配对",
                    "6. 注册后台同步",
                ].iter().enumerate() {
                    let (fill, edge) = if i < self.stage {
                        (CARD2, C::from_rgb(29, 74, 62))
                    } else if i == self.stage {
                        (C::from_rgb(13, 42, 35), GREEN)
                    } else {
                        (CARD2, EDGE)
                    };
                    e::Frame::new()
                        .fill(fill)
                        .stroke(Stroke::new(1.0_f32, edge))
                        .corner_radius(11.)
                        .inner_margin(e::Margin::symmetric(15, 13))
                        .show(ui, |ui| {
                            ui.set_min_width(ui.available_width());
                            ui.horizontal(|ui| {
                                let (rect, _) =
                                    ui.allocate_exact_size(vec2(30., 30.), e::Sense::hover());
                                let painter = ui.painter_at(rect);
                                let centre = rect.center();
                                if i < self.stage {
                                    painter.circle_filled(centre, 15., GREEN_DARK);
                                    painter.line_segment(
                                        [centre + vec2(-6., 0.), centre + vec2(-1.5, 4.5)],
                                        Stroke::new(2.4_f32, GREEN),
                                    );
                                    painter.line_segment(
                                        [centre + vec2(-1.5, 4.5), centre + vec2(7., -4.5)],
                                        Stroke::new(2.4_f32, GREEN),
                                    );
                                } else if i == self.stage {
                                    painter.circle_filled(centre, 15., GREEN);
                                    // Spinner arc.
                                    let t = ui.ctx().input(|input| input.time) as f32;
                                    let points: Vec<_> = (0..=20)
                                        .map(|k| {
                                            let a = t * 6. + k as f32 / 20. * 4.2;
                                            centre + vec2(a.cos(), a.sin()) * 8.
                                        })
                                        .collect();
                                    painter.add(e::Shape::line(
                                        points,
                                        Stroke::new(3_f32, DARK_FG),
                                    ));
                                    ui.ctx().request_repaint();
                                } else {
                                    painter.circle_filled(centre, 15., C::from_rgb(34, 56, 76));
                                    painter.text(
                                        centre + vec2(0., text_dy(14.)),
                                        Align2::CENTER_CENTER,
                                        format!("{}", i + 1),
                                        FontId::proportional(14.),
                                        FAINT,
                                    );
                                }
                                ui.vertical(|ui| {
                                    label_bold(ui, stage, 14.5,
                                        if i < self.stage { GREEN } else { TEXT });
                                    label(ui, if i < self.stage {
                                        "已完成"
                                    } else if i == self.stage && i == 2 && restart_waiting {
                                        "请在确认对话框中批准"
                                    } else if i == self.stage {
                                        "正在执行…"
                                    } else {
                                        "等待中"
                                    }, 12.5, MUTED);
                                });
                            });
                        });
                }
                note_box(ui, true, |ui| {
                    label(ui, "安装过程中无法取消。请勿关闭此窗口。", 13., AMBER);
                });
            });
        } else if let Some(error) = self.setup_error {
            // A declined confirmation is not a failure: say so plainly
            // instead of showing the generic failure screen with its
            // recovery warnings.
            let cancelled = error == headset::CANCELLED;
            card(ui, |ui| {
                if cancelled {
                    label(ui, "安装已取消", 30., AMBER);
                    dots(ui, &[(2, "启用 SSH"), (2, "地址与密码输入"), (0, "安装"), (0, "校准")]);
                    label(ui, error, 14., TEXT);
                } else {
                    label(ui, "安装失败", 30., AMBER);
                    label(ui, "无法完成安装处理。错误详情可在操作日志中确认。", 13., MUTED);
                    dots(ui, &[(2, "启用 SSH"), (2, "地址与密码输入"), (3, "安装"), (0, "校准")]);
                    label(ui, error, 14., TEXT);
                    error_box(ui, |ui| {
                        label_bold(ui, "状态取决于失败的步骤。", 13.5, TEXT);
                        label(ui, "连接、认证或重启确认前失败时，设备设置未变更。安装途中失败时，会尝试恢复到之前的安装，但不保证恢复成功。重试前请用「查询版本」确认当前状态。", 13.5, RED);
                    });
                }
            });
            if !cancelled {
                card(ui, |ui| {
                    label_bold(ui, "执行日志", 16., TEXT);
                    let start = self.log.len().saturating_sub(6);
                    for line in self.log.iter().skip(start) {
                        ui.label(T::new(line.as_str()).size(14.).monospace().color(log_color(line)));
                    }
                });
            }
            ui.horizontal(|ui| {
                let w = (ui.available_width() - 2. * GAP) / 3.;
                if button_h(ui, "再次尝试", w, BTN_MAIN_H, true) {
                    self.setup_error = None;
                    self.start("install");
                }
                if button_h(ui, "查看操作日志", w, BTN_MAIN_H, false) {
                    self.page = 2;
                }
                if button_h(ui, "关闭", w, BTN_MAIN_H, false) {
                    self.setup_error = None;
                }
            });
        } else if self.setup_done {
            card(ui, |ui| {
                label(ui, "安装完成", 30., GREEN);
                label(ui, "头显和此电脑的安装、配对和后台同步（自动同步）注册已完成。接下来是校准。", 13., MUTED);
                dots(ui, &[(2, "启用 SSH"), (2, "地址与密码输入"), (2, "安装"), (1, "校准")]);
                if let Some(message) = self.setup_message {
                    note_box(ui, false, |ui| {
                        label(ui, message, 13., TEXT);
                    });
                }
            });
            num_card(ui, "1", false, "重启电脑端 SteamVR（仅当已启动时）",
                "若安装时电脑端 SteamVR 已启动，请重启。未启动则无需操作。", false);
            num_card(ui, "2", false, "在 SteamVR 仪表板中校准",
                "在 SteamVR 仪表板的「简单设置」中，先记录张开状态，再记录握紧状态。", false);
            num_card(ui, "3", false, "启动 Steam Link 并确认双手同步",
                "启动 Steam Link，确认双手均已同步。", false);
            ui.horizontal(|ui| {
                let w = (ui.available_width() - GAP) / 2.;
                if button_h(ui, "查看使用方法", w, BTN_MAIN_H, true) {
                    self.page = 1;
                }
                if button_h(ui, "关闭", w, BTN_MAIN_H, false) {
                    self.setup_done = false;
                    self.setup_message = None;
                }
            });
        }
    }
    fn status_card(&mut self, ui: &mut e::Ui, m: &Monitor) -> Option<&'static str> {
        let mut action = None;
        let (title, hint, accent) = m.prompt();
        card(ui, |ui| {
            ui.horizontal(|ui| {
                ui.vertical(|ui| {
                    ui.set_width(ui.available_width() - 150.);
                    ui.horizontal(|ui| {
                        label(ui, title, 30., accent);
                        // Pause sits beside the both-hands-synced title,
                        // only once sync is actually running. Resume
                        // stays in the summary even while offline.
                        if m.hands == 3
                            && m.link
                            && m.enabled
                            && button_h(ui, "暂停自动同步按钮", 210., BTN_SMALL_H, false)
                        {
                            action = Some("pc_disable");
                        }
                    });
                    label(ui, hint, 13., MUTED);
                });
                ui.vertical(|ui| {
                    ui.set_width(141.);
                    ui.with_layout(e::Layout::right_to_left(e::Align::Min), |ui| {
                        label(ui, &m.hz.map(|f| format!("{f:.1} Hz"))
                            .unwrap_or_else(|| "— Hz".to_owned()), 30., TEXT);
                    });
                    ui.with_layout(e::Layout::right_to_left(e::Align::Min), |ui| {
                        label(ui, "同步发送频率", 11.5, MUTED);
                    });
                });
            });
            station(ui, m);
            label(ui, "左右手频率为 SteamVR 每秒成功提交的手骨次数，可能与发送频率不同。", 13., MUTED);
        });
        action
    }

    fn conn_state(&self) -> ConnState {
        if matches!(self.busy_action, Some("query" | "probe"))
            || self.reconnect.as_ref().is_some_and(|j| j.rx.is_some())
        {
            ConnState::Checking
        } else if self.login_error == Some(headset::AUTH) {
            ConnState::Auth
        } else if self.login_error == Some(headset::TRUST) {
            ConnState::Trust
        } else if self.connect_error {
            ConnState::Offline
        } else if self.driver_check_failed {
            ConnState::DriverFail
        } else if self.checked || self.headset_version.is_some() {
            ConnState::Connected
        } else if self.reconnect.is_some() || self.monitor.paired {
            ConnState::Offline
        } else {
            ConnState::Unknown
        }
    }
    // The Home main (install) button appears only when the headset side
    // is uninstalled or unreachable AND the PC side has no driver either.
    fn install_needed(&self, m: &Monitor) -> bool {
        !m.driver
            && (self.headset_version.as_deref() == Some("none")
                || matches!(
                    self.conn_state(),
                    ConnState::Offline
                        | ConnState::Auth
                        | ConnState::Trust
                        | ConnState::DriverFail
                ))
    }
    // Saved-login recovery, staged. A fingerprint mismatch offers only
    // re-fetching the fingerprint: confirmation replaces the saved pin
    // and continues to password authentication with the saved password.
    // Only if that password is then rejected does the login-failure
    // stage appear: left retries with the same password, right deletes
    // the saved credential and goes to re-entry.
    fn recovery_buttons(
        &mut self,
        ui: &mut e::Ui,
        error: &'static str,
    ) -> Option<&'static str> {
        let mut action = None;
        if error == headset::TRUST {
            if button(ui, "重新获取 fingerprint", ui.available_width(), true) {
                self.retrust = true;
                self.allow_saved_retry = true;
                self.save = true;
                self.password_stage = false;
                self.connect_error = false;
                action = Some(self.pending.take().unwrap_or("query"));
            }
            return action;
        }
        ui.horizontal(|ui| {
            let w = (ui.available_width() - GAP) / 2.;
            if button(ui, "用相同密码重试", w, true) {
                self.allow_saved_retry = true;
                self.password_stage = false;
                self.connect_error = false;
                action = Some(self.pending.take().unwrap_or("query"));
            }
            if button_danger(ui, "删除凭据并重新输入", w) {
                self.reenter_after_forget = true;
                action = Some("forget");
            }
        });
        action
    }
    // Connection-state banner, separate from the setup-complete tag:
    // checking = neutral + spinner, offline = amber + reason + retry
    // (+ auto-retry note while a background retry is scheduled),
    // connected = green.
    fn connection_banner(
        &mut self,
        ui: &mut e::Ui,
        m: &Monitor,
    ) -> Option<&'static str> {
        let state = self.conn_state();
        if state == ConnState::Unknown {
            return None;
        }
        let ip = if self.address.is_empty() {
            self.last_address.clone()
        } else {
            self.address.clone()
        };
        let (dot, title, body): (C, &str, String) = match state {
            ConnState::Checking => (
                MUTED,
                "连接状态：确认中",
                tr("正在自动连接 {}…").replace("{}", &ip),
            ),
            ConnState::Connected => (
                GREEN,
                "连接状态：已连接",
                if self.headset_version.as_deref() == Some("none") {
                    tr("{} 连接正常。Steam Frame 侧驱动／软件未安装。").replace("{}", &ip)
                } else {
                    tr("{} 连接正常，驱动也已确认。").replace("{}", &ip)
                },
            ),
            ConnState::Auth => (
                AMBER,
                "连接状态：未连接（SSH 登录失败）",
                tr("保存的密码无法登录。可以用相同密码重试，或删除凭据并重新输入。")
                    .to_owned(),
            ),
            ConnState::Trust => (
                AMBER,
                "连接状态：未连接（fingerprint 不一致）",
                tr("主机 fingerprint 与保存记录不一致。请选择「重新获取 fingerprint」，确认显示的 fingerprint 是自己的头显后再继续。")
                    .to_owned(),
            ),
            ConnState::DriverFail => (
                AMBER,
                "连接状态：已连接・驱动确认失败",
                tr("已连接头显，但未能取得驱动版本。").to_owned(),
            ),
            _ => (
                AMBER,
                "连接状态：未连接",
                if self.install_needed(m) {
                    tr("头显无法连接，且 PC 侧也未安装驱动。可以一并安装。").to_owned()
                } else if !self.stored {
                    tr("未保存登录信息，无法自动连接。请重试并输入密码。").to_owned()
                } else {
                    tr("头显无响应。请检查电源、休眠或 IP 地址变化。").to_owned()
                },
            ),
        };
        let (fill, edge, title_color) = match state {
            ConnState::Checking => (CARD2, EDGE, TEXT),
            ConnState::Connected => (C::from_rgb(13, 42, 35), C::from_rgb(29, 74, 62), GREEN),
            _ => (C::from_rgb(36, 29, 13), C::from_rgb(107, 85, 24), AMBER),
        };
        let mut action = None;
        e::Frame::new()
            .fill(fill)
            .stroke(Stroke::new(1.0_f32, edge))
            .corner_radius(11.)
            .inner_margin(e::Margin::symmetric(14, 12))
            .show(ui, |ui| {
                ui.set_min_width(ui.available_width());
                ui.horizontal(|ui| {
                    let (rect, _) =
                        ui.allocate_exact_size(vec2(16., 26.), e::Sense::hover());
                    ui.painter_at(rect).circle_filled(rect.center(), 6., dot);
                    label_bold(ui, title, 14.5, title_color);
                    if state == ConnState::Checking {
                        ui.spinner();
                    }
                });
                label(ui, &body, 13., MUTED);
                match state {
                    ConnState::Offline | ConnState::DriverFail
                        if !self.install_needed(m) =>
                    {
                        ui.horizontal(|ui| {
                            let w = (ui.available_width() - GAP) / 2.;
                            if button(ui, "重试连接", w, true) {
                                action = Some(if self.stored && self.save {
                                    "query"
                                } else {
                                    "probe"
                                });
                            }
                            if self.reconnect.is_some() {
                                label(ui, "自动重试中", 12.5, MUTED);
                            }
                        });
                    }
                    ConnState::Auth | ConnState::Trust => {
                        if let Some(error) = self.login_error.filter(|_| self.stored) {
                            action = self.recovery_buttons(ui, error);
                        }
                    }
                    _ => {}
                }
            });
        action
    }
    // Auto-detect button; after a failed scan the button itself becomes
    // the failure message and pressing it scans again.
    fn detect_button(&mut self, ui: &mut e::Ui, width: f32) {
        if self.scan.is_some() {
            ui.horizontal(|ui| {
                ui.spinner();
                label(ui, "正在查找头显…", 13., GREEN);
            });
        } else if self.results.as_ref().is_some_and(|h| h.is_empty()) {
            if button_outline(
                ui,
                "未检测到 IP 地址／重试",
                width,
                BTN_H,
                C::from_rgb(36, 29, 13),
                AMBER,
                C::from_rgb(107, 85, 24),
            ) {
                self.discover();
            }
        } else if button(ui, "自动发现", width, false) {
            self.discover();
        }
    }
    // Several detected candidates: a popup asks which address to use.
    // Choosing one puts it in the input field; cancelling (button or
    // Escape) leaves the field unchanged. Shown only when no other
    // modal or operation is in the way, so dialogs never stack.
    fn ip_choice_modal(&mut self, ctx: &e::Context) {
        if self.busy.is_some() || self.confirm.is_some() || self.restart.is_some() {
            return;
        }
        let Some(hits) = self.ip_choice.clone() else {
            return;
        };
        let mut chosen = None;
        let mut cancelled = ctx.input(|i| i.key_pressed(e::Key::Escape));
        let id = e::Id::new("ip-choice");
        e::Modal::new(id)
            .area(e::Modal::default_area(id).fade_in(false))
            .backdrop_color(C::from_black_alpha(184))
            .frame(
                e::Frame::new()
                    .fill(C::from_rgb(19, 32, 47))
                    .stroke(Stroke::new(1.0_f32, C::from_rgb(44, 74, 99)))
                    .inner_margin(26)
                    .corner_radius(16.),
            )
            .show(ctx, |ui| {
                ui.set_width(468.);
                label_bold(ui, "请选择头显的 IP 地址", 19., TEXT);
                label(
                    ui,
                    "多链路可能显示同一头显的多个地址。任选可用地址，首次登录请核对指纹。",
                    13.5,
                    MUTED,
                );
                for &(ip, source) in &hits {
                    let name = format!("{} ・ {}", ip, tr(source.label()));
                    if choice(
                        ui,
                        vec2(ui.available_width(), ROW_HEIGHT),
                        &name,
                        Some(ip) == self.identity,
                        false,
                    )
                    .clicked()
                    {
                        chosen = Some(ip);
                    }
                }
                if button(ui, "取消", ui.available_width(), false) {
                    cancelled = true;
                }
            });
        if let Some(ip) = chosen {
            self.ip_choice = None;
            self.address = ip.to_string();
            self.identity_changed();
        } else if cancelled {
            self.ip_choice = None;
        }
    }
    fn summary_card(&mut self, ui: &mut e::Ui, m: &Monitor) {
        let mut action = None;
        card(ui, |ui| {
            ui.horizontal(|ui| {
                label_bold(ui, "设置", 16., TEXT);
                tag(ui, "已完成", 0);
                ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                    let pc = match self.pc_state {
                        pc_manage::State::Missing => tr("未安装").to_owned(),
                        pc_manage::State::Update | pc_manage::State::Cleanup => {
                            tr("有更新").to_owned()
                        }
                        _ => env!("CARGO_PKG_VERSION").to_owned(),
                    };
                    let hmd = match self.headset_version.as_deref() {
                        None => "—".to_owned(),
                        Some("none") => tr("未安装").to_owned(),
                        Some("unknown") => tr("旧版").to_owned(),
                        Some(v) => v.to_owned(),
                    };
                    label(ui, &tr("头显 {} ・ PC {}")
                        .replacen("{}", &hmd, 1).replacen("{}", &pc, 1), 13., GREEN);
                });
            });
            let ip = if self.address.is_empty() {
                self.last_address.clone()
            } else {
                self.address.clone()
            };
            let body = match (ip.is_empty(), m.enabled) {
                (false, true) => tr("{} 已配对。自动同步已启用。通常只需启动 Steam Link 即可使用。")
                    .replace("{}", &ip),
                (false, false) => tr("{} 已配对。自动同步已暂停。恢复后只需启动 Steam Link 即可使用。")
                    .replace("{}", &ip),
                (true, true) => tr("已配对。自动同步已启用。通常只需启动 Steam Link 即可使用。").to_owned(),
                (true, false) => tr("已配对。自动同步已暂停。恢复后只需启动 Steam Link 即可使用。").to_owned(),
            };
            label(ui, &body, 13., MUTED);
            // "Done" above only means setup is complete; the live
            // connection state is the banner below.
            if let Some(a) = self.connection_banner(ui, m) {
                action = Some(a);
            }
            // No main install button on Home. Resume stays even while
            // offline; pause lives beside the both-hands-synced title.
            if !m.enabled {
                let w = (ui.available_width() - GAP) / 2.;
                if button(ui, "恢复自动同步按钮", w, false) {
                    action = Some("pc_enable");
                }
            }
        });
        if let Some(a) = action {
            self.start(a);
        }
    }
    fn setup_intro(&self, ui: &mut e::Ui) {
        card(ui, |ui| {
            label(ui, "需要设置", 30., GREEN);
            label(ui, "将驱动安装到头显和此电脑并配对。需要几分钟。", 13., MUTED);
            dots(ui, &[(4, "启用 SSH"), (4, "地址与密码输入"), (0, "安装"), (0, "校准")]);
        });
    }
    fn error_screen(&mut self, ui: &mut e::Ui) {
        let mut action = None;
        card(ui, |ui| {
            label(ui, "无法连接头显", 30., AMBER);
            let ip = if self.address.is_empty() {
                self.last_address.clone()
            } else {
                self.address.clone()
            };
            label(ui, &tr("{} 连接超时。设置未变更。").replace("{}", &ip), 13., MUTED);
            dots(ui, &[(3, "头显无响应"), (5, "SSH 登录"), (5, "驱动确认"), (5, "配对")]);
        });
        card(ui, |ui| {
            label_bold(ui, "请确认", 16., TEXT);
            for (left, right) in [
                ("头显电源与休眠", "请从休眠唤醒"),
                ("网络", "是否与电脑连接同一局域网"),
                ("IP 地址", "重启后可能改变"),
                ("SSH 设置", "开发者模式和 SSH 是否已启用"),
            ] {
                ui.horizontal(|ui| {
                    label(ui, left, 13.5, TEXT);
                    ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                        label(ui, right, 12.5, MUTED);
                    });
                });
                ui.separator();
            }
            ui.horizontal(|ui| {
                let width = ui.available_width();
                if !self.last_address.is_empty() {
                    let w = (width - GAP) / 2.;
                    let text = tr("输入上次的 IP 地址（{}）").replace("{}", &self.last_address);
                    if button_text(ui, &text, w, false) {
                        self.address = self.last_address.clone();
                        self.identity_changed();
                    }
                    self.detect_button(ui, w);
                } else {
                    self.detect_button(ui, width);
                }
            });
            label(ui, "头显的 IP 地址", 12.5, MUTED);
            let width = ui.available_width();
            ui.add(
                e::TextEdit::singleline(&mut self.address)
                    .desired_width(width - 2. * INPUT_MARGIN as f32)
                    .hint_text(tr("例如 192.168.1.20"))
                    .font(FontId::proportional(17.))
                    .margin(e::Margin::symmetric(INPUT_MARGIN, 12))
                    .char_limit(15),
            );
            self.identity_changed();
            ui.horizontal(|ui| {
                let w = (ui.available_width() - GAP) / 2.;
                if button(ui, "重试连接", w, true) {
                    action = Some(if self.stored && self.save { "query" } else { "probe" });
                }
                if button(ui, "查看操作日志", w, false) {
                    self.page = 2;
                }
            });
            label(ui, "SSH 密码在连接和 fingerprint 确认后输入。已保存时会自动登录。", 13., MUTED);
        });
        if let Some(a) = action {
            self.start(a);
        }
    }
    fn home(&mut self, ui: &mut e::Ui) {
        if self.guide {
            self.guide_page(ui);
            return;
        }
        if self.password_stage {
            self.password_page(ui);
            return;
        }
        if self.busy_action == Some("install") || self.setup_error.is_some() || self.setup_done {
            self.setup_card(ui);
            return;
        }
        let m = self.monitor.clone();
        if self.connect_error && !m.paired {
            // Checklist error screen is only for first-time setup
            // failure. Once paired, Home stays put and the connection
            // banner reports the failure, even after a manual retry.
            self.error_screen(ui);
            if m.driver {
                self.maintenance(ui);
            }
            return;
        }
        if m.paired && m.driver {
            // Setup complete: status, summary, driver management. The
            // connection card (and its version check) is not shown; the
            // only version check is in the management heading.
            if let Some(a) = self.status_card(ui, &m) {
                self.start(a);
            }
            self.summary_card(ui, &m);
            self.maintenance(ui);
        } else if !m.paired && !m.driver {
            self.setup_intro(ui);
            self.connection(ui, true, true);
        } else {
            if let Some(a) = self.status_card(ui, &m) {
                self.start(a);
            }
            if m.paired {
                let mut action = None;
                card(ui, |ui| {
                    action = self.connection_banner(ui, &m);
                });
                if let Some(a) = action {
                    self.start(a);
                }
            }
            // Recovery buttons already live in the banner when paired.
            self.connection(ui, false, !m.paired);
            self.maintenance(ui);
        }
    }
    // Saved-login recovery, shown wherever the connection card or the
    // setup summary is. Returns an action for the caller to start.
    fn login_recovery(&mut self, ui: &mut e::Ui) -> Option<&'static str> {
        let error = self.login_error.filter(|_| self.stored)?;
        label(
            ui,
            if error == headset::TRUST {
                "主机 fingerprint 与保存记录不一致。请选择「重新获取 fingerprint」，确认显示的 fingerprint 是自己的头显后再继续。"
            } else {
                "保存的密码无法登录。可以用相同密码重试，或删除凭据并重新输入。"
            },
            13.,
            AMBER,
        );
        self.recovery_buttons(ui, error)
    }
    fn version_box(&self, ui: &mut e::Ui) {
        let app = env!("CARGO_PKG_VERSION");
        let (hmd_text, hmd_tag) = match self.headset_version.as_deref() {
            None => ("—".to_owned(), ("未确认", 1)),
            Some("none") => (tr("HMD 驱动／软件").to_owned(), ("未安装", 1)),
            Some("unknown") => (
                tr("HMD 驱动／软件：{}（此应用为 {}）")
                    .replacen("{}", tr("旧版"), 1).replacen("{}", app, 1),
                ("有更新", 2),
            ),
            Some(v) if v == app => (
                tr("HMD 驱动／软件：{}（此应用为 {}）")
                    .replacen("{}", v, 1).replacen("{}", app, 1),
                ("最新", 0),
            ),
            Some(v) => (
                tr("HMD 驱动／软件：{}（此应用为 {}）")
                    .replacen("{}", v, 1).replacen("{}", app, 1),
                ("有更新", 2),
            ),
        };
        let (pc_text, pc_tag) = match self.pc_state {
            pc_manage::State::Current | pc_manage::State::Restart => (
                tr("PC 驱动：{}").replace("{}", app),
                ("最新", 0),
            ),
            pc_manage::State::Missing => (tr("仅管理电脑").to_owned(), ("未安装", 1)),
            _ => (tr("仅管理电脑").to_owned(), ("有更新", 2)),
        };
        let warn = hmd_tag.1 == 2 || pc_tag.1 == 2;
        note_box(ui, warn, |ui| {
            label_bold(ui, "版本确认结果", 13., TEXT);
            for (text, (tag_text, kind)) in [(hmd_text, hmd_tag), (pc_text, pc_tag)] {
                ui.horizontal(|ui| {
                    label(ui, &text, 13.5, TEXT);
                    ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                        tag(ui, tag_text, kind);
                    });
                });
                ui.separator();
            }
        });
    }
    fn connection(&mut self, ui: &mut e::Ui, show_version_check: bool, show_recovery: bool) {
        let mut action = None;
        card(ui, |ui| {
            ui.horizontal(|ui| {
                label_bold(ui, "连接到头显", 16., TEXT);
                ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                    if let Some(job) = &self.reconnect {
                        if job.rx.is_some() {
                            label(ui, "正在自动连接…", 13., GREEN);
                            ui.spinner();
                        } else {
                            label(ui, "等待头显上线", 13., AMBER);
                        }
                    } else if self.monitor.paired {
                        tag(ui, "本机已配对", 0);
                    }
                });
            });
            ui.horizontal_wrapped(|ui| {
                label(ui, "首次使用请在头显的「Steam 设置 ＞ 系统 ＞ 启用开发者模式」中开启，并设置用户密码。", 13., MUTED);
                if ui.link(T::new(tr("设置方法")).color(GREEN).size(15.)).clicked() {
                    self.guide = true;
                }
            });
            self.detect_button(ui, ui.available_width());
            label(ui, "头显的 IP 地址", 12.5, MUTED);
            let width = ui.available_width();
            ui.add(
                e::TextEdit::singleline(&mut self.address)
                    .desired_width(width - 2. * INPUT_MARGIN as f32)
                    .hint_text(tr("例如 192.168.1.20"))
                    .font(FontId::proportional(17.))
                    .margin(e::Margin::symmetric(INPUT_MARGIN, 12))
                    .char_limit(15),
            );
            self.identity_changed();
            if show_recovery {
                if let Some(a) = self.login_recovery(ui) {
                    action = Some(a);
                }
            }
            // Main button full width; version check is a secondary button
            // here only when driver management (with its own check in the
            // heading) is not on screen.
            // Home main button: only during first setup / pairing, or
            // when the headset side is uninstalled/unreachable and the
            // PC side has no driver either (install both together).
            let m = self.monitor.clone();
            if !m.paired || self.install_needed(&m) {
                if self.install_needed(&m) {
                    if button_main(
                        ui,
                        self.action_label("install"),
                        Some("连接并确认 fingerprint 后输入 SSH 密码"),
                        ui.available_width(),
                    ) {
                        action = Some("install");
                    }
                } else if self.checked {
                    if button_main(ui, self.action_label("install"),
                        Some("已是最新版本的部分会被跳过"), ui.available_width()) {
                        action = Some("install");
                    }
                } else if button_main(ui, "连接头显",
                    Some("连接并确认 fingerprint 后输入 SSH 密码"), ui.available_width()) {
                    action = Some(if self.stored && self.save { "query" } else { "probe" });
                }
            }
            if show_version_check && button(ui, "查询版本", ui.available_width(), false) {
                action = Some("query");
            }
            if self.checked {
                self.version_box(ui);
            }
            let note = if self.checked {
                format!("{} {}", tr("已是最新版本的部分会被跳过。"),
                    tr("电脑 SteamVR 可保持关闭。头显 SteamVR 会在确认后重启。保存的密码仅保存在此 Windows 账户。"))
            } else {
                tr("电脑 SteamVR 可保持关闭。头显 SteamVR 会在确认后重启。保存的密码仅保存在此 Windows 账户。")
                    .to_owned()
            };
            label(ui, &note, 13., MUTED);
        });
        if let Some(a) = action {
            self.start(a);
        }
    }
    fn maintenance(&mut self, ui: &mut e::Ui) {
        use pc_manage::State;
        let state = self.pc_state;
        let mut action = None;
        card(ui, |ui| {
            ui.horizontal(|ui| {
                label_bold(ui, "驱动管理", 16., TEXT);
                ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                    // The single version check for this state.
                    if button_outline(ui, "查询版本", 210., BTN_SMALL_H, BTN, TEXT, EDGE) {
                        action = Some("query");
                    }
                });
            });
            ui.columns(2, |cols| {
                for (i, ui) in cols.iter_mut().enumerate() {
                    let pc = i == 1;
                    subcard(ui, |ui| {
                        ui.horizontal(|ui| {
                            label_bold(ui, if pc { "仅管理电脑" } else { "HMD 驱动／软件" }, 15., TEXT);
                            ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                                if pc {
                                    label(ui, state.label(), 13., match state {
                                        State::Current => GREEN,
                                        State::Missing => MUTED,
                                        _ => AMBER,
                                    });
                                } else if let Some(v) = &self.headset_version {
                                    label(ui, match v.as_str() {
                                        "none" => "未安装", "unknown" => "旧版", s => s,
                                    }, 13., if v == "none" || v == "unknown" {
                                        AMBER
                                    } else {
                                        GREEN
                                    });
                                } else {
                                    // Version not confirmed yet.
                                    label(ui, "—", 13., MUTED);
                                }
                            });
                        });
                        ui.horizontal(|ui| {
                            let w = (ui.available_width() - GAP) / 2.;
                            let update = if pc {
                                state == State::Update
                            } else {
                                matches!(self.headset_version.as_deref(),
                                    Some(v) if v != "none" && v != env!("CARGO_PKG_VERSION"))
                            };
                            if button(ui, "安装 / 更新", w, update) {
                                action = Some(if pc { "pc_install" } else { "frame_install" });
                            }
                            if button_danger(ui, "卸载驱动", w) {
                                action = Some(if pc { "pc_remove" } else { "frame_remove" });
                            }
                        });
                        // Only claim enabled/disabled when the state is
                        // known: PC from its registration, HMD from a
                        // version query. Unknown HMD state points at the
                        // version check in the heading instead of toggling.
                        let (toggle, toggle_action): (&str, Option<&'static str>) = if pc {
                            match state {
                                State::Missing => ("未安装", None),
                                State::Cleanup => ("待清理", None),
                                _ if self.monitor.enabled => {
                                    ("驱动已启用", Some("pc_disable"))
                                }
                                _ => ("驱动已禁用", Some("pc_enable")),
                            }
                        } else {
                            match self.headset_version.as_deref() {
                                None => ("启用状态未确认", None),
                                Some("none") => ("未安装", None),
                                Some(_) if self.disabled => {
                                    ("驱动已禁用", Some("frame_enable"))
                                }
                                Some(_) => ("驱动已启用", Some("frame_disable")),
                            }
                        };
                        let (fill, fg, border) = match toggle {
                            "驱动已启用" => (C::from_rgb(13, 42, 35), GREEN, GREEN),
                            "驱动已禁用" => {
                                (C::from_rgb(42, 31, 13), C::from_rgb(245, 181, 68),
                                 C::from_rgb(245, 181, 68))
                            }
                            _ => (BTN, MUTED, EDGE),
                        };
                        let clicked = ui
                            .add_enabled_ui(toggle_action.is_some(), |ui| {
                                button_outline(ui, toggle, ui.available_width(), BTN_H,
                                    fill, fg, border)
                            })
                            .inner;
                        if clicked {
                            action = toggle_action;
                        }
                        let hint = if !pc {
                            "仅玩一体机时使用。卸载保留本项目校准。"
                        } else {
                            match state {
                                State::Restart => "请重启电脑 SteamVR 以加载更新。",
                                State::Cleanup => "退出电脑 SteamVR 后再次卸载。",
                                _ => "无需连接头显，保留配对和校准。",
                            }
                        };
                        label(ui, hint, 13.,
                            if matches!(state, State::Restart | State::Cleanup) && pc {
                                AMBER
                            } else {
                                MUTED
                            });
                    });
                }
            });
            // Note inside the card, left-aligned with the card content.
            label(ui, "禁用后驱动、校准值和配对仍保留。禁用 HMD 后也不会向 PC 发送补偿。仅禁用 PC 时，头显单独使用仍可补偿。", 13., MUTED);
        });
        if let Some(a) = action {
            self.start(a);
        }
    }
    fn check_drivers(&mut self) {
        if self.preview.is_some() || self.busy.is_some() {
            return;
        }
        self.reconnect = None;
        if self.identity.is_some() && (self.save && self.stored || !self.password.is_empty()) {
            self.start("query");
            return;
        }
        self.owners.retain(|s| !s.starts_with("PC ·"));
        self.candidates.retain(|s| !s.starts_with("PC ·"));
        let (tx, rx) = mpsc::channel();
        self.local_busy = true;
        self.busy = Some(rx);
        self.record("重新检查插件");
        thread::spawn(move || {
            driver_info::pc(&tx);
            let _ = tx.send(headset::Event::Done(Ok(
                "仅检查了电脑。查询头显版本可同时检查头显插件。",
            )));
        });
    }
    fn log_view(&mut self, ui: &mut e::Ui) {
        card(ui, |ui| {
            ui.horizontal(|ui| {
                label_bold(ui, "执行日志", 16., TEXT);
                ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                    label(ui, "本次会话", 13., MUTED);
                });
            });
            label(ui, "仅记录本次操作，不包含 IP、密码或配对密钥。", 13., MUTED);
            for line in &self.log {
                ui.label(T::new(line.as_str()).size(14.).monospace().color(log_color(line)));
            }
        });
        ui.horizontal(|ui| {
            let w = (ui.available_width() - 2. * GAP) / 3.;
            if button(ui, "复制日志", w, true) {
                let mut lines = vec![
                    format!("Frame Finger Tuning {}", env!("CARGO_PKG_VERSION")),
                    format!(
                        "{} | driver={} paired={} sync={} received={} submitted={} relay_hz={}",
                        self.versions(),
                        self.monitor.driver,
                        self.monitor.paired,
                        self.monitor.enabled,
                        self.monitor.received,
                        self.monitor.hands,
                        self.monitor.hz.unwrap_or(0.)
                    ),
                ];
                lines.push(format!(
                    "Relay direct={:?} missed={} mode={}",
                    self.monitor.direct, self.monitor.missed, self.monitor.mode
                ));
                lines.push(format!(
                    "SteamVR submissions L={} R={}",
                    hz_text(self.monitor.hand_hz[0]),
                    hz_text(self.monitor.hand_hz[1])
                ));
                let [held, expired, gap] = self.monitor.gaps;
                lines.push(format!(
                    "Relay held_ticks={held} expirations={expired} max_gap_ms={gap}"
                ));
                let history = self.log.clone();
                let (tx, rx) = mpsc::channel();
                self.copy_pending = Some(rx);
                let ctx = ui.ctx().clone();
                thread::spawn(move || {
                    lines.extend(driver_info::snapshot_lines());
                    lines.extend(history);
                    let _ = tx.send(lines.join("\r\n"));
                    ctx.request_repaint();
                });
            }
            let check = ui
                .add_enabled_ui(self.busy.is_none(), |ui| button(ui, "重新检查插件", w, false))
                .inner;
            if check {
                self.check_drivers();
            }
            if button(ui, "清空", w, false) {
                self.log.clear();
            }
        });
        label(ui, "「重新检查插件」会检查可能影响输入的 SteamVR 插件注册与加载情况。即使检测到，也不代表一定冲突。", 13., MUTED);
    }
    fn help(&mut self, ui: &mut e::Ui) {
        num_card(ui, "1", false, "安装驱动",
            "在首页输入头显 IP 地址和 SSH 密码，选择「一键安装」。电脑 SteamVR 可保持关闭，头显 SteamVR 会在确认后重启。", false);
        num_card(ui, "2", false, "校准手指",
            "在 SteamVR 仪表板开启补偿，依次记录张开状态和握紧状态。无名指与小指一起动时，再做分指校准。食指轻触扳机、中指轻触握把是基准姿势。", false);
        num_card(ui, "3", false, "开始游戏",
            "关闭两端仪表板并连接 Steam Link。首页显示双手同步即准备完成，此窗口可以关闭。", false);
        num_card(ui, "?", true, "遇到问题时",
            "手指不动或读数为空时，请唤醒两只手柄并关闭仪表板。单手同步时检查另一只手柄电源。候选地址有多个时优先上次的连接。仍无法解决时，复制操作日志并附上复现步骤报告。", false);
        num_card(ui, "i", false, "后台运行与多链路",
            "配对成功后，SteamVR 自动启动后台同步。只有手动打开本程序才显示首页。同一台头显可能显示多个地址，选可用的地址即可，不必为每条链路配对。保存凭据后，打开本程序会自动连接上次配对的头显。", false);
        num_card(ui, "i", false, "校准不舒服",
            "无名指与小指一起动？在头显点「分指校准」，无名指稍靠上，小指稍靠下。拇指末节跟随三分区弯曲，Steam 键加深弯曲，View／菜单键让末节伸直。要恢复原生效果，请在头显同时关闭补偿和手骨映射。— 表示暂无统计，0 Hz 表示暂无有效手骨帧，目标为 100 Hz。", false);
    }
}
impl eframe::App for Desk {
    fn update(&mut self, ctx: &e::Context, _: &mut eframe::Frame) {
        self.tick();
        if let Some(rx) = self.copy_pending.take() {
            match rx.try_recv() {
                Ok(text) => {
                    ctx.copy_text(text);
                    self.note("日志已复制。", GREEN);
                }
                Err(mpsc::TryRecvError::Empty) => self.copy_pending = Some(rx),
                Err(mpsc::TryRecvError::Disconnected) => self.note("没有可用的插件记录。", AMBER),
            }
        }
        if self.busy.is_some() && ctx.input(|i| i.viewport().close_requested()) {
            ctx.send_viewport_cmd(e::ViewportCommand::CancelClose);
            self.note("请等待当前操作结束。", AMBER);
        }
        ctx.request_repaint_after(Duration::from_millis(
            if self.busy.is_some() || self.scan.is_some() {
                140
            } else if self.page == 0 {
                210
            } else {
                900
            },
        ));
        e::CentralPanel::default()
            .frame(e::Frame::new().fill(BG).inner_margin(22))
            .show(ctx, |ui| {
                ui.horizontal(|ui| {
                    logo(ui);
                    ui.vertical(|ui| {
                        ui.spacing_mut().item_spacing.y = 0.;
                        label_bold(ui, "Frame 指尖调校", 21., TEXT);
                        label(ui, "STEAM FRAME / PCVR", 11.5, MUTED);
                    });
                    ui.with_layout(e::Layout::right_to_left(e::Align::Center), |ui| {
                        label(ui, concat!("v", env!("CARGO_PKG_VERSION")), 12.5, MUTED);
                        for (code, name, width) in
                            [("ja", "日本語", 74.), ("zh", "中文", 62.), ("en", "English", 86.)]
                        {
                            let selected = language::code() == code;
                            let clicked = if selected {
                                button_outline(ui, name, width, LANG_H,
                                    C::from_rgb(13, 42, 35), GREEN, GREEN)
                            } else {
                                button_h(ui, name, width, LANG_H, false)
                            };
                            if clicked
                                && self.preview.is_none()
                            {
                                if language::set(code).is_ok() {
                                    style(ctx);
                                    self.notice = None;
                                    ctx.send_viewport_cmd(e::ViewportCommand::Title(
                                        tr("Frame 指尖调校").to_owned(),
                                    ));
                                    ctx.request_repaint();
                                } else {
                                    self.note("无法保存显示语言。", AMBER);
                                }
                            }
                        }
                    });
                });
                ui.add_space(12.);
                ui.horizontal(|ui| {
                    for (i, name) in ["首页", "快速帮助", "执行日志"].iter().enumerate() {
                        if button_h(
                            ui,
                            name,
                            (ui.available_width() - GAP * (2 - i) as f32) / (3 - i) as f32,
                            TAB_H,
                            self.page == i,
                        ) {
                            self.page = i;
                            self.confirm = None
                        }
                    }
                });
                ui.add_space(6.);
                if let Some(v) = &self.available {
                    ui.horizontal_wrapped(|ui| {
                        label(ui, &format!("{}  v{v}", tr("发现新版本")), 17., GREEN);
                        ui.hyperlink_to(tr("前往 GitHub 下载 ↗"), updates::PAGE);
                    });
                }
                if !self.candidates.is_empty() {
                    ui.horizontal_wrapped(|ui| {
                        label(ui, "可能相关的驱动，尚未确认冲突。", 15., AMBER);
                        label(ui, &self.candidates.join("  /  "), 15., TEXT);
                        if self.candidates.iter().any(|s|s.contains("Bigscreen Beyond Utility")){
                            label(ui,"仅使用 Steam Frame 通常无需 Beyond 工具。若启动游戏时 SteamVR 崩溃，可检查是否仍在加载该插件。",14.,MUTED);
                        }
                    });
                    label(
                        ui,
                        "若输入异常，可在 SteamVR 管理加载项中逐个停用并重启对照。",
                        14.,
                        MUTED,
                    );
                }
                if !self.owners.is_empty() {
                    ui.horizontal_wrapped(|ui| {
                        label(
                            ui,
                            "其他模块正在处理输入，未必存在冲突。若追踪异常，请在执行日志核对模块名。",
                            15.,
                            AMBER,
                        );
                        label(ui, &self.owners.join("  /  "), 14., TEXT);
                    });
                }
                let setup_screen = self.page == 0
                    && (self.busy_action == Some("install")
                        || self.setup_error.is_some()
                        || self.setup_done);
                if let Some((t, c, end)) = &self.notice {
                    if !setup_screen && (self.busy.is_some() || Instant::now() < *end) {
                        e::Frame::new()
                            .inner_margin(e::Margin::symmetric(14, 10))
                            .fill(BTN)
                            .stroke(Stroke::new(1.0_f32, EDGE))
                            .corner_radius(10.)
                            .show(ui, |ui| {
                                ui.set_min_width(ui.available_width());
                                ui.horizontal_wrapped(|ui| {
                                    if self.busy.is_some() {
                                        ui.spinner();
                                    }
                                    label(ui, t, 14., *c);
                                });
                            });
                    }
                }
                e::ScrollArea::vertical()
                    .id_salt(self.page)
                    .auto_shrink([false, false])
                    .stick_to_bottom(self.page == 2)
                    .show(ui, |ui| {
                        ui.add_enabled_ui(
                            (self.busy.is_none() || self.page == 2) && self.confirm.is_none() && self.restart.is_none() && self.ip_choice.is_none(),
                            |ui| match self.page {
                                0 => self.home(ui),
                                1 => self.help(ui),
                                _ => self.log_view(ui),
                            },
                        );
                    });
            });
        if let Some((streaming, blocked, _)) = &self.restart {
            let mut answer =
                if ctx.input(|i| i.key_pressed(e::Key::Escape) || i.viewport().close_requested()) {
                    Some(false)
                } else {
                    None
                };
            let id = e::Id::new("restart-headset");
            e::Modal::new(id)
                .area(e::Modal::default_area(id).fade_in(false))
                .backdrop_color(C::from_black_alpha(184))
                .frame(
                    e::Frame::new()
                        .fill(C::from_rgb(19, 32, 47))
                        .stroke(Stroke::new(1.0_f32, C::from_rgb(44, 74, 99)))
                        .inner_margin(26)
                        .corner_radius(16.),
                )
                .show(ctx, |ui| {
                    ui.set_width(468.);
                    label_bold(ui, "确认重启头显 SteamVR", 19., TEXT);
                    label(ui, "安装需要重启头显上的 SteamVR，串流会中断。", 13.5, MUTED);
                    if *blocked {
                        label(
                            ui,
                            "检测到 SteamVR 安全模式封锁。确认安装后仅尝试恢复本驱动。",
                            13.5,
                            AMBER,
                        );
                    }
                    if *streaming {
                        label(ui, "串流正在进行，继续会断开本次连接。", 13.5, AMBER);
                    }
                    ui.horizontal(|ui| {
                        let w = (ui.available_width() - GAP) / 2.;
                        if button(ui, "取消", w, false) {
                            answer = Some(false);
                        }
                        if button(ui, "重启并继续", w, true) {
                            answer = Some(true);
                        }
                    });
                });
            if let Some(value) = answer {
                if let Some((_, _, reply)) = self.restart.take() {
                    let _ = reply.send(value);
                }
            }
        }
        if let Some(act) = self.confirm.filter(|_| self.restart.is_none()) {
            if ctx.input(|i| i.key_pressed(e::Key::Escape)) {
                self.confirm = None;
            } else {
                let mut answer = None;
                let id = e::Id::new("confirm-action");
                e::Modal::new(id)
                    .area(e::Modal::default_area(id).fade_in(false))
                    .backdrop_color(C::from_black_alpha(184))
                    .frame(
                        e::Frame::new()
                            .fill(C::from_rgb(19, 32, 47))
                            .stroke(Stroke::new(1.0_f32, C::from_rgb(44, 74, 99)))
                            .inner_margin(26)
                            .corner_radius(16.),
                    )
                    .show(ctx, |ui| {
                        ui.set_width(468.);
                        let title = match act {
                            "frame_remove" => tr("卸载 HMD 驱动／软件吗？").to_owned(),
                            "pc_remove" => tr("卸载 PC 驱动吗？").to_owned(),
                            "forget" => tr("删除保存的信息吗？").to_owned(),
                            "uninstall" => tr("卸载双端驱动吗？").to_owned(),
                            _ => tr("确定要{}吗？").replace("{}", tr(operation(act))),
                        };
                        label_bold(ui, &title, 19., TEXT);
                        label(
                            ui,
                            match act {
                                "forget" => "仅删除当前地址保存在 Windows 中的 SSH 凭据。",
                                "pc_remove" => "仅删除 PC 驱动，HMD 保持不变。",
                                "frame_remove" => "仅删除 HMD 驱动／软件，PC 保持不变。",
                                _ => "将移除双端驱动、本机配对及所选地址的凭据。头显 SteamVR 将重启并中断串流。仅保留本项目校准，清除上游旧配置。",
                            },
                            13.5,
                            MUTED,
                        );
                        let (removed, kept, warnings): (&str, &str, &[&str]) = match act {
                            "frame_remove" => (
                                "HMD 侧驱动／软件",
                                "校准值、PC 驱动和配对",
                                &["头显 SteamVR 将重启，串流会断开", "不影响与其他电脑的配对"],
                            ),
                            "pc_remove" => (
                                "PC 驱动和自动同步注册",
                                "校准值、HMD 驱动／软件和配对",
                                &["同步将停止，重启电脑 SteamVR 后生效", "不影响与其他电脑的配对"],
                            ),
                            "forget" => (
                                "此地址保存的 SSH 登录信息和 fingerprint 记录",
                                "驱动、校准值和配对",
                                &[],
                            ),
                            _ => (
                                "双端驱动、本机配对和所选地址的凭据",
                                "校准值",
                                &["头显 SteamVR 将重启，串流会断开"],
                            ),
                        };
                        label(ui, &format!("{} {}", tr("将删除的内容："), tr(removed)), 13.5, TEXT);
                        label(ui, &format!("{} {}", tr("将保留的内容："), tr(kept)), 13.5, TEXT);
                        for warning in warnings {
                            label(ui, &format!("・{}", tr(warning)), 13.5, AMBER);
                        }
                        ui.horizontal(|ui| {
                            let w = (ui.available_width() - GAP) / 2.;
                            if button(ui, "取消", w, false) {
                                answer = Some(false);
                            }
                            let confirm_label = match act {
                                "frame_remove" | "pc_remove" => "卸载驱动",
                                "forget" => "忘记凭据",
                                _ => "一键卸载",
                            };
                            if button_danger(ui, confirm_label, w) {
                                answer = Some(true);
                            }
                        });
                    });
                match answer {
                    Some(true) => self.start(act),
                    Some(false) => {
                        self.confirm = None;
                        self.reenter_after_forget = false;
                    }
                    None => {}
                }
            }
        }
        self.ip_choice_modal(ctx);
        if let Some(path) = &self.preview {
            self.frames += 1;
            if self.frames == 5 {
                ctx.send_viewport_cmd(e::ViewportCommand::Screenshot(e::UserData::default()));
            }
            let mut captured = false;
            ctx.input(|i| {
                for event in &i.events {
                    if let e::Event::Screenshot { image, .. } = event {
                        let mut b =
                            format!("P6\n{} {}\n255\n", image.width(), image.height()).into_bytes();
                        for p in &image.pixels {
                            b.extend_from_slice(&p.to_array()[..3]);
                        }
                        let _ = fs::write(path, b);
                        captured = true;
                    }
                }
            });
            if captured || self.frames > 55 {
                ctx.send_viewport_cmd(e::ViewportCommand::Close);
            }
            ctx.request_repaint();
        }
    }
}
pub fn open(args: &[String]) -> io::Result<()> {
    let preview = args.get(2).map(PathBuf::from);
    let demo_restart = preview.is_some() && args.get(5).is_some_and(|s| s == "restart");
    let demo_saved = preview.is_some() && args.get(5).is_some_and(|x| x == "saved");
    let demo_hits = demo_saved
        || (preview.is_some()
            && args
                .get(5)
                .is_some_and(|x| matches!(x.as_str(), "results" | "update" | "checked" | "ip-choice")));
    let demo = if preview.is_some() {
        args.get(5).map(|x| x.as_str()).unwrap_or("")
    } else {
        ""
    };
    if preview.is_some() {
        language::init(args.get(4).map(|v| v.as_str()).unwrap_or("zh"));
    } else {
        language::read();
    }
    let page = args
        .get(3)
        .and_then(|s| s.parse::<usize>().ok())
        .unwrap_or(0)
        .min(2);
    let mut counters = SubmissionCounters::default();
    let (mut m, addr) = if preview.is_some() {
        (
            Monitor {
                installed: true,
                running: true,
                link: true,
                enabled: true,
                driver: true,
                paired: true,
                hands: 3,
                received: 3,
                hz: Some(99.9),
                hand_hz: [Some(89.8), Some(90.1)],
                direct: Some(true),
                missed: 0,
                gaps: [0; 3],
                mode: 13,
                issue: String::new(),
            },
            if demo_hits {
                "192.168.1.20".into()
            } else {
                String::new()
            },
        )
    } else {
        (Monitor::read(&pc_dir()?, &mut counters), String::new())
    };
    if matches!(demo, "first" | "checked" | "guide" | "password" | "error") {
        m = Monitor {
            installed: true,
            ..Default::default()
        };
    }
    let demo_log = preview.is_some() && page == 2;
    let mut pc_cache = pc_manage::Cache::default();
    let pc_state = if preview.is_none() {
        pc_cache.read(&pc_dir()?, m.running)
    } else if !m.driver {
        pc_manage::State::Missing
    } else if args.get(5).is_some_and(|x| x == "update") {
        pc_manage::State::Update
    } else {
        pc_manage::State::Current
    };
    let icon = eframe::icon_data::from_png_bytes(include_bytes!("../assets/app-icon.png"))
        .map_err(io::Error::other)?;
    let mut viewport = e::ViewportBuilder::default()
        .with_icon(icon)
        .with_inner_size([848., if language::code() == "ja" { 962. } else { 918. }])
        .with_min_inner_size([760., 610.]);
    if preview.is_some() {
        viewport = viewport.with_position([-2400., -1500.]).with_active(false);
    }
    let options = eframe::NativeOptions {
        viewport,
        centered: preview.is_none(),
        ..Default::default()
    };
    eframe::run_native(
        tr("Frame 指尖调校"),
        options,
        Box::new(move |cc| {
            style(&cc.egui_ctx);
            let mut desk = Desk {
                page,
                address: addr,
                reconnect: None,
                update_check: preview.is_none().then(updates::check),
                available: None,
                owners: Vec::new(),
                candidates: Vec::new(),
                password: credentials::Secret::default(),
                identity: if demo_saved {
                    Some(Ipv4Addr::new(192, 168, 1, 20))
                } else {
                    None
                },
                save: demo_saved,
                stored: demo_saved,
                pc_runtime: if preview.is_some() {
                    "2.19.7".into()
                } else {
                    logged_steamvr_version()
                },
                frame_runtime: demo_saved.then(|| ("2.19.5".into(), "0.5.12".into())),
                headset_version: demo_saved.then(|| env!("CARGO_PKG_VERSION").to_owned()),
                disabled: false,
                opened: Instant::now(),
                log: VecDeque::from([format!(
                    "Frame Finger Tuning   {}",
                    env!("CARGO_PKG_VERSION")
                )]),
                scan: None,
                ip_choice: None,
                results: if demo_hits {
                    Some(vec![
                        (Ipv4Addr::new(192, 168, 1, 20), discovery::Source::Name),
                        (Ipv4Addr::new(192, 168, 1, 24), discovery::Source::Paired),
                    ])
                } else {
                    None
                },
                monitor: m,
                counters,
                pc_cache,
                pc_state,
                local_busy: false,
                next: Instant::now(),
                notice: None,
                busy: None,
                copy_pending: None,
                guide: false,
                password_stage: false,
                connect_error: false,
                setup_done: false,
                setup_error: None,
                setup_message: None,
                login_error: None,
                driver_check_failed: false,
                allow_saved_retry: false,
                retrust: false,
                reenter_after_forget: false,
                verified: None,
                password_hint: false,
                checked: false,
                last_address: String::new(),
                busy_action: None,
                pending: None,
                stage: 0,
                restart: if demo_restart {
                    Some((true, false, mpsc::channel().0))
                } else {
                    None
                },
                confirm: None,
                preview,
                frames: 0,
            };
            desk.restore_pair();
            match demo {
                "guide" => desk.guide = true,
                "password" => {
                    desk.address = "192.168.1.20".into();
                    desk.identity = Some(Ipv4Addr::new(192, 168, 1, 20));
                    desk.password_stage = true;
                    desk.save = true;
                }
                "checked" => {
                    desk.identity = Some(Ipv4Addr::new(192, 168, 1, 20));
                    desk.checked = true;
                    desk.headset_version = Some("1.1.2".into());
                }
                "installing" => {
                    desk.busy_action = Some("install");
                    desk.stage = 3;
                }
                "done" => desk.setup_done = true,
                "failed" => {
                    desk.setup_error = Some(headset::CONNECT);
                    desk.record("安装失败");
                }
                "error" => {
                    desk.address = "192.168.1.20".into();
                    desk.identity = Some(Ipv4Addr::new(192, 168, 1, 20));
                    desk.last_address = "192.168.1.20".into();
                    desk.connect_error = true;
                }
                "confirm" => desk.confirm = Some("frame_remove"),
                // Connection-state previews (c01-c08 equivalents) built
                // from the real state fields the banner derives from.
                "c-checking" | "c-offline" | "c-auth" | "c-trust" | "c-driverfail"
                | "c-connected" | "c-paused" | "c-install" => {
                    desk.address = "192.168.1.20".into();
                    desk.last_address = "192.168.1.20".into();
                    desk.identity = Some(Ipv4Addr::new(192, 168, 1, 20));
                    desk.stored = true;
                    desk.save = true;
                    if demo != "c-connected" {
                        desk.monitor.link = false;
                        desk.monitor.hands = 0;
                        desk.monitor.received = 0;
                        desk.monitor.hz = None;
                        desk.monitor.hand_hz = [None, None];
                        desk.headset_version = None;
                        desk.frame_runtime = None;
                    } else {
                        desk.checked = true;
                        desk.headset_version =
                            Some(env!("CARGO_PKG_VERSION").to_owned());
                    }
                    let waiting = |desk: &mut Desk, active: bool| {
                        let mut job =
                            Reconnect::new(Ipv4Addr::new(192, 168, 1, 20));
                        job.attempts = 1;
                        job.next = Instant::now() + Duration::from_secs(3600);
                        if active {
                            // Preview never ticks the job (see
                            // reconnect_tick), so a dropped sender is fine.
                            job.rx = Some(mpsc::channel().1);
                        }
                        desk.reconnect = Some(job);
                    };
                    match demo {
                        "c-checking" => waiting(&mut desk, true),
                        "c-offline" => {
                            desk.connect_error = true;
                            waiting(&mut desk, false);
                        }
                        "c-auth" => desk.login_error = Some(headset::AUTH),
                        "c-trust" => desk.login_error = Some(headset::TRUST),
                        "c-driverfail" => {
                            desk.driver_check_failed = true;
                            waiting(&mut desk, false);
                        }
                        "c-paused" => {
                            desk.monitor.enabled = false;
                            desk.connect_error = true;
                            waiting(&mut desk, false);
                        }
                        "c-install" => {
                            desk.monitor.driver = false;
                            desk.monitor.enabled = false;
                            desk.pc_state = pc_manage::State::Missing;
                            desk.connect_error = true;
                        }
                        _ => {}
                    }
                }
                "results" | "ip-choice" => {
                    desk.monitor = Monitor {
                        installed: true,
                        ..Default::default()
                    };
                    desk.address = String::new();
                    desk.identity = None;
                    desk.ip_choice = desk.results.clone();
                }
                "detectfail" => {
                    desk.monitor = Monitor {
                        installed: true,
                        ..Default::default()
                    };
                    desk.results = Some(Vec::new());
                }
                "password-auth" | "password-trust" => {
                    desk.address = "192.168.1.20".into();
                    desk.identity = Some(Ipv4Addr::new(192, 168, 1, 20));
                    desk.password_stage = true;
                    desk.stored = true;
                    desk.save = true;
                    desk.login_error = Some(if demo == "password-trust" {
                        headset::TRUST
                    } else {
                        headset::AUTH
                    });
                }
                _ => {
                    if desk.monitor.paired && desk.headset_version.is_none() {
                        desk.address = "192.168.1.20".into();
                        desk.last_address = "192.168.1.20".into();
                        desk.identity = Some(Ipv4Addr::new(192, 168, 1, 20));
                        desk.headset_version = Some(env!("CARGO_PKG_VERSION").to_owned());
                    }
                }
            }
            if demo_log {
                for line in [
                    "已找到候选地址，请核对头显。",
                    "查询版本",
                    "正在连接头显并校验指纹…",
                    "正在检查头显安装和串流状态…",
                    "Frame · pgrep vrlinkrunthread  [ok  rc=1  7 ms]",
                    "Frame · systemctl is-active steamvr  [ok  rc=0  12 ms]",
                    "Frame · python3 (SSH)  [ok  rc=0  80 ms]",
                    "头显驱动与面板运行正常。",
                ] {
                    desk.record(line);
                }
            }
            Ok(Box::new(desk))
        }),
    )
    .map_err(|err| io::Error::other(err.to_string()))
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn install_or_upgrade() {
        use pc_manage::State::*;
        for state in [Current, Update, Restart] {
            for version in ["0.5.8", env!("CARGO_PKG_VERSION")] {
                assert_eq!(install_label(true, state, Some(version)), "一键升级");
                assert_eq!(install_label(false, state, Some(version)), "一并安装驱动（Steam Frame／PC）");
            }
            for version in [None, Some("none"), Some("unknown")] {
                assert_eq!(install_label(true, state, version), "一并安装驱动（Steam Frame／PC）");
            }
        }
        for state in [Missing, Cleanup] {
            assert_eq!(install_label(true, state, Some("1.0.0")), "一并安装驱动（Steam Frame／PC）");
        }
    }
    #[test]
    fn restore_only_recorded_private_address() {
        let mut peer = serde_json::json!({"id":"a".repeat(32),"host":"10.0.0.20"});
        assert_eq!(paired_address(&peer), Some(Ipv4Addr::new(10, 0, 0, 20)));
        for invalid in ["127.0.0.1", "example.invalid", "8.8.8.8", ""] {
            peer["host"] = invalid.into();
            assert_eq!(paired_address(&peer), None);
        }
        assert_eq!(
            paired_address(&serde_json::json!({"host":"10.0.0.20"})),
            None
        );
    }
    #[test]
    fn retry_only_transient_and_bounded() {
        let mut job = Reconnect::new(Ipv4Addr::new(10, 0, 0, 20));
        job.attempts = 1;
        assert!(!job.retry(headset::AUTH));
        assert!(!job.retry(headset::TRUST));
        assert!(!job.retry(headset::CANCELLED));
        assert!(job.retry("driver check failed"));
        assert!(job.retry(headset::CONNECT));
        assert!(job.next > Instant::now());
        job.attempts = 2;
        assert!(job.retry(headset::CONNECT));
        job.attempts = 3;
        assert!(!job.retry(headset::CONNECT));
    }
    #[test]
    #[ignore = "Read-only version query on the last paired headset with its saved login"]
    fn reconnect_saved_pair() {
        let ip = paired_address(&pairing::load().unwrap()).unwrap();
        assert!(
            credentials::exists(&credentials::target(headset::USER, ip)),
            "No saved login"
        );
        let mut job = Reconnect::new(ip);
        job.begin();
        let mut version = None;
        loop {
            match job
                .rx
                .as_ref()
                .unwrap()
                .recv_timeout(Duration::from_secs(30))
                .unwrap()
            {
                headset::Event::Version(v, _) => version = Some(v),
                headset::Event::Done(result) => {
                    result.unwrap();
                    break;
                }
                _ => {}
            }
        }
        println!("Detected headset version {}", version.as_deref().unwrap());
        let mut cache = pc_manage::Cache::default();
        let root = pc_dir().unwrap();
        let monitor = Monitor::read(&root, &mut SubmissionCounters::default());
        println!(
            "Action {}",
            install_label(
                monitor.driver,
                cache.read(&root, monitor.running),
                version.as_deref()
            )
        );
    }
    #[test]
    fn state() {
        let mut m = Monitor {
            installed: true,
            ..Monitor::default()
        };
        assert_eq!(m.prompt().0, "准备连接头显");
        m.paired = true;
        m.driver = true;
        assert_eq!(m.prompt().0, "自动同步已暂停");
        m.enabled = true;
        assert_eq!(m.prompt().0, "等待 SteamVR");
        m.running = true;
        assert_eq!(m.prompt().0, "等待串流");
        m.hands = 3;
        assert_ne!(m.prompt().0, "双手同步中");
        m.link = true;
        assert_eq!(m.prompt().0, "双手同步中");
        m.enabled = false;
        assert_eq!(m.prompt().0, "自动同步已暂停");
        m.enabled = true;
        m.hands = 0;
        m.received = 3;
        assert_eq!(m.prompt().0, "已收到手骨");
    }
    #[test]
    fn legacy_requires_increasing_counters_and_active_hands() {
        let t = Instant::now();
        let mut sample = SubmissionCounters::default();
        let a = "pid=12 ready devices=[1, 2] active=[true, true] submitted=[30, 70]";
        let b = "pid=12 ready devices=[1, 2] active=[true, true] submitted=[35, 78]";
        assert_eq!(sample.read(a, true, t), (3, 0));
        assert_eq!(sample.read(b, true, t + Duration::from_millis(800)), (3, 3));
        assert_eq!(sample.read(b, true, t + Duration::from_secs(3)), (3, 0));
        assert_eq!(
            sample.read(
                &b.replace("35, 78", "39, 78"),
                true,
                t + Duration::from_secs(4)
            ),
            (3, 1)
        );
        assert_eq!(
            sample.read(&b.replace("12", "18"), true, t + Duration::from_secs(5)),
            (3, 0)
        );
        assert_eq!(sample.read(a, false, t + Duration::from_secs(6)), (0, 0));
    }
    #[test]
    fn busy_snapshot_needs_advancing_counts_and_live_packet() {
        let now = Instant::now();
        let mut state = SubmissionCounters::default();
        let a="pid=22 ready devices=[1, 2] active=[true, true] received=3 synced=3 hands=3 submitted=[836, 834]";
        let b="pid=22 ready devices=[1, 2] active=[false, true] received=2 synced=2 hands=3 submitted=[869, 867]";
        assert_eq!(state.read(a, true, now), (3, 3));
        assert_eq!(
            state.read(b, true, now + Duration::from_millis(350)),
            (3, 3)
        );
        assert_eq!(
            state.read(b, true, now + Duration::from_millis(560)),
            (3, 3)
        );
        assert_eq!(
            state.read(b, true, now + Duration::from_millis(800)),
            (2, 2)
        );
        assert_eq!(
            state.read(
                &b.replace("hands=3", "hands=2").replace("869", "890"),
                true,
                now + Duration::from_millis(850)
            ),
            (2, 2)
        );
        assert_eq!(
            state.read(b, false, now + Duration::from_millis(900)),
            (0, 0)
        );
    }
    #[test]
    fn hand_rates_never_assume_a_relay_rate() {
        let sample = "pid=1 left_hz=90.25 right_hz=118.75 output_hz=100";
        assert_eq!(hand_rates(sample, true, 3), [Some(90.25), Some(118.75)]);
        assert_eq!(hand_rates(sample, true, 2), [None, Some(118.75)]);
        assert_eq!(hand_rates(sample, false, 3), [None, None]);
        assert_eq!(
            hand_rates("left_hz=0 right_hz=-1", true, 3),
            [Some(0.), None]
        );
        assert_eq!(
            hand_rates("left_hz=NaN output_hz=100", true, 3),
            [None, None]
        );
    }
    #[test]
    fn rate_is_independent_of_driver_submission() {
        let line = "valid_hz=98.75 output_hz=99.00 hands=3";
        assert_eq!(relay_rate(line, true), Some(98.75));
        assert_eq!(relay_rate(line, false), None);
        assert_eq!(relay_rate("hands=0 valid_hz=71.00", true), Some(0.));
        assert_eq!(relay_rate("output_hz=99.1", true), Some(99.1));
        assert_eq!(relay_rate("output_hz=NaN", true), None);
        let m = Monitor {
            installed: true,
            driver: true,
            paired: true,
            running: true,
            link: true,
            enabled: true,
            hz: Some(99.),
            ..Default::default()
        };
        assert_eq!(m.prompt().0, "正在发送手骨");
    }
    #[test]
    fn submission_requires_fresh_driver_success() {
        assert_eq!(
            submission_state("active=[true, true] submitted=[0, 0]", true),
            (0, 0)
        );
        assert_eq!(submission_state("received=3 synced=0", true), (3, 0));
        assert_eq!(submission_state("received=1 synced=3", true), (1, 1));
        assert_eq!(submission_state("received=3 synced=3", false), (0, 0));
        assert_eq!(submission_state("received=3 synced=3", true), (3, 3));
    }
    #[test]
    fn address_tiles_select_exactly_one() {
        let ctx = e::Context::default();
        let mut selected = 0;
        let mut rects = [e::Rect::NOTHING; 2];
        let mut frame = |events: Vec<e::Event>| {
            let _ = ctx.run(
                e::RawInput {
                    events,
                    ..Default::default()
                },
                |ctx| {
                    e::CentralPanel::default().show(ctx, |ui| {
                        ui.horizontal(|ui| {
                            for (index, rect) in rects.iter_mut().enumerate() {
                                let r = choice(
                                    ui,
                                    vec2(320., ROW_HEIGHT),
                                    "Example",
                                    index == selected,
                                    false,
                                );
                                *rect = r.rect;
                                if r.clicked() {
                                    selected = index;
                                }
                            }
                        });
                    });
                },
            );
            (selected, rects)
        };
        let (_, areas) = frame(vec![]);
        assert!(!areas[0].intersects(areas[1]));
        for index in [1, 1, 0] {
            let pos = areas[index].center();
            let click = |pressed| {
                vec![
                    e::Event::PointerMoved(pos),
                    e::Event::PointerButton {
                        pos,
                        button: e::PointerButton::Primary,
                        pressed,
                        modifiers: Default::default(),
                    },
                ]
            };
            frame(click(true));
            assert_eq!(frame(click(false)).0, index);
        }
    }
    #[test]
    fn credential_tile_is_one_hit_target() {
        let ctx = e::Context::default();
        let mut state = false;
        let mut rect = e::Rect::NOTHING;
        let mut frame = |events: Vec<e::Event>, enabled: bool| {
            let _ = ctx.run(
                e::RawInput {
                    events,
                    ..Default::default()
                },
                |ctx| {
                    e::CentralPanel::default().show(ctx, |ui| {
                        ui.add_enabled_ui(enabled, |ui| {
                            rect = save_toggle(ui, &mut state, 282.).rect;
                        });
                    });
                },
            );
            (state, rect)
        };
        let (_, area) = frame(vec![], true);
        assert_eq!(area.height(), ROW_HEIGHT);
        for (x, enabled, want) in [(15., true, true), (251., true, false), (15., false, false)] {
            let pos = pos2(area.left() + x, area.center().y);
            let click = |pressed| {
                vec![
                    e::Event::PointerMoved(pos),
                    e::Event::PointerButton {
                        pos,
                        button: e::PointerButton::Primary,
                        pressed,
                        modifiers: Default::default(),
                    },
                ]
            };
            frame(click(true), enabled);
            assert_eq!(frame(click(false), enabled).0, want);
        }
    }
    #[test]
    fn validate() {
        assert!(address("steamos@10.1.1.2").is_err());
        assert!(address("10.1.1.2").is_ok());
        assert!(address("--bad@10.1.1.2").is_err());
        assert!(address("8.8.8.8").is_err());
    }
}
