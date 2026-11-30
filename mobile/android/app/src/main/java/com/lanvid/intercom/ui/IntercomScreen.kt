package com.lanvid.intercom.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.waitForUpOrCancellation
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.VolumeOff
import androidx.compose.material.icons.automirrored.filled.VolumeUp
import androidx.compose.material.icons.filled.*
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lanvid.intercom.IntercomUiState
import com.lanvid.intercom.IntercomViewModel
import java.util.Locale

@Composable
fun IntercomScreen(vm: IntercomViewModel) {
    val ui by vm.ui.collectAsState()
    val desks by vm.discovery.desks.collectAsState()
    val pal = StudioPalette.forTheme(ui.darkTheme)
    val haptics = LocalHapticFeedback.current

    var showConnectSheet by remember { mutableStateOf(false) }
    var showSettingsSheet by remember { mutableStateOf(false) }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(pal.canvas)
            .windowInsetsPadding(WindowInsets.safeDrawing)
    ) {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(horizontal = 16.dp, vertical = 10.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            // 1. Top Studio Status Bar
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Row(
                    modifier = Modifier
                        .weight(1f)
                        .clip(RoundedCornerShape(12.dp))
                        .background(pal.card)
                        .border(
                            1.dp,
                            if (ui.isConnected) pal.green.copy(alpha = 0.45f) else pal.border,
                            RoundedCornerShape(12.dp)
                        )
                        .clickable { showConnectSheet = true }
                        .padding(horizontal = 12.dp, vertical = 9.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Box(
                        modifier = Modifier
                            .size(9.dp)
                            .clip(CircleShape)
                            .background(if (ui.isConnected) pal.green else pal.amber)
                    )
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            text = if (ui.isConnected) ui.connectedDeskName
                            else tr(ui.langUk, "Підключити пульт", "Connect Desk"),
                            color = pal.textPrimary,
                            fontWeight = FontWeight.SemiBold,
                            fontSize = 14.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                        Text(
                            text = if (ui.isConnected)
                                "${ui.connectedIp}:${ui.connectedPort} · ${ui.bitrateKbps}k ${ui.frameMs}ms FEC"
                            else tr(ui.langUk, "Натисніть для пошуку в Wi-Fi", "Tap to discover on Wi-Fi"),
                            color = pal.textSecondary,
                            fontFamily = FontFamily.Monospace,
                            fontSize = 11.sp,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                    Icon(
                        imageVector = Icons.Default.KeyboardArrowDown,
                        contentDescription = null,
                        tint = pal.textMuted,
                        modifier = Modifier.size(18.dp)
                    )
                }

                IconButton(
                    onClick = { vm.toggleSpeakerOut() },
                    modifier = Modifier
                        .size(42.dp)
                        .clip(RoundedCornerShape(11.dp))
                        .background(if (ui.speakerOut) pal.blue.copy(alpha = 0.16f) else pal.card)
                        .border(1.dp, pal.border, RoundedCornerShape(11.dp))
                ) {
                    Icon(
                        imageVector = if (ui.speakerOut) Icons.AutoMirrored.Filled.VolumeUp else Icons.Default.Hearing,
                        contentDescription = null,
                        tint = if (ui.speakerOut) pal.blue else pal.textSecondary
                    )
                }

                IconButton(
                    onClick = { showSettingsSheet = true },
                    modifier = Modifier
                        .size(42.dp)
                        .clip(RoundedCornerShape(11.dp))
                        .background(pal.card)
                        .border(1.dp, pal.border, RoundedCornerShape(11.dp))
                ) {
                    Icon(
                        imageVector = Icons.Default.Tune,
                        contentDescription = null,
                        tint = pal.textPrimary
                    )
                }
            }

            // 2. Broadcast Tally & Director IFB Card
            TallyAndIfbCard(ui = ui, pal = pal)

            // 3. Isolated Group Selector Card
            IsolatedGroupCard(ui = ui, pal = pal, onJoin = { gid ->
                haptics.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                vm.joinGroup(gid)
            })

            // 4. Giant Ergonomic PTT & Latch Deck (fills vertical middle cleanly)
            PttDeckCard(
                ui = ui,
                pal = pal,
                modifier = Modifier.weight(1f),
                onPtt = { held ->
                    haptics.performHapticFeedback(HapticFeedbackType.LongPress)
                    vm.setPtt(held)
                },
                onLatch = { vm.toggleLatch() },
                onChime = { vm.triggerChime() },
                onMicMute = { vm.toggleMicMute() },
                onListenMute = { vm.toggleListenMute() }
            )

            // 5. Bottom STFT Noise Suppressor & Live Bitrate Strip
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(14.dp))
                    .background(pal.card)
                    .border(1.dp, pal.border, RoundedCornerShape(14.dp))
                    .padding(horizontal = 12.dp, vertical = 8.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Box(
                    modifier = Modifier
                        .clip(RoundedCornerShape(7.dp))
                        .background(if (ui.nrEnabled) pal.purple.copy(alpha = 0.18f) else pal.pillTrack)
                        .border(
                            1.dp,
                            if (ui.nrEnabled) pal.purple.copy(alpha = 0.6f) else pal.border,
                            RoundedCornerShape(7.dp)
                        )
                        .clickable { vm.updateNr(!ui.nrEnabled, ui.nrIntensity) }
                        .padding(horizontal = 9.dp, vertical = 5.dp)
                ) {
                    Text(
                        text = if (ui.nrEnabled) "NR ${(ui.nrIntensity * 100).toInt()}%" else "NR OFF",
                        color = if (ui.nrEnabled) pal.purple else pal.textMuted,
                        fontFamily = FontFamily.Monospace,
                        fontWeight = FontWeight.Bold,
                        fontSize = 11.sp
                    )
                }

                Slider(
                    value = ui.nrIntensity,
                    onValueChange = { v -> vm.updateNr(v > 0.01f, v) },
                    modifier = Modifier.weight(1f),
                    colors = SliderDefaults.colors(
                        thumbColor = Color.White,
                        activeTrackColor = pal.purple,
                        inactiveTrackColor = pal.pillTrack
                    )
                )

                Text(
                    text = String.format(Locale.US, "↑%.0f ↓%.0f kbps", ui.txKbps, ui.rxKbps),
                    color = pal.textSecondary,
                    fontFamily = FontFamily.Monospace,
                    fontWeight = FontWeight.SemiBold,
                    fontSize = 11.sp
                )
            }
        }

        // Toast Banner
        ui.toast?.let { msg ->
            Box(
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .padding(bottom = 24.dp)
                    .clip(RoundedCornerShape(12.dp))
                    .background(pal.cardElevated)
                    .border(1.dp, pal.blue, RoundedCornerShape(12.dp))
                    .padding(horizontal = 16.dp, vertical = 10.dp)
            ) {
                Text(msg, color = pal.textPrimary, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
            }
        }
    }

    if (showConnectSheet) {
        ConnectDeskDialog(
            ui = ui,
            desks = desks,
            pal = pal,
            onRefresh = { vm.discovery.refresh() },
            onConnect = { ip, port, name ->
                vm.connect(ip, port, name)
                showConnectSheet = false
            },
            onDisconnect = { vm.disconnect() },
            onDismiss = { showConnectSheet = false }
        )
    }

    if (showSettingsSheet) {
        SettingsDialog(
            ui = ui,
            pal = pal,
            onUpdate = { updated ->
                vm.updateSettings(
                    stationLabel = updated.stationLabel,
                    micGain = updated.micGain,
                    rxVolume = updated.rxVolume,
                    bitrateKbps = updated.bitrateKbps,
                    frameMs = updated.frameMs,
                    inbandFec = updated.inbandFec,
                    dtxEnabled = updated.dtxEnabled,
                    speechClarity = updated.speechClarity,
                    wifiRedundancy = updated.wifiRedundancy,
                    darkTheme = updated.darkTheme,
                    langUk = updated.langUk
                )
            },
            onDismiss = { showSettingsSheet = false }
        )
    }
}

@Composable
private fun TallyAndIfbCard(ui: IntercomUiState, pal: StudioPalette) {
    val isPgm = ui.tallyState == 2
    val isPvw = ui.tallyState == 1
    val bg = when {
        isPgm -> pal.red
        isPvw -> pal.green
        else -> pal.card
    }
    val fg = if (isPgm || isPvw) Color.White else pal.textPrimary
    val title = when {
        isPgm -> tr(ui.langUk, "В ЕФІРІ · ON AIR", "PROGRAM · ON AIR")
        isPvw -> tr(ui.langUk, "ПРЕВ'Ю · PVW", "PREVIEW · PVW")
        else -> tr(ui.langUk, "ОЧІКУВАННЯ · STBY", "STANDBY · STBY")
    }

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(bg)
            .border(
                width = if (isPgm || isPvw || ui.directorSpeaking) 1.5.dp else 1.dp,
                color = when {
                    isPgm -> pal.red
                    isPvw -> pal.green
                    ui.directorSpeaking -> pal.amber
                    else -> pal.border
                },
                shape = RoundedCornerShape(16.dp)
            )
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(title, color = fg, fontWeight = FontWeight.ExtraBold, fontSize = 18.sp)
                Text(
                    text = ui.assignedLabel.ifEmpty { ui.stationLabel } +
                        if (ui.recTrigger) "  ·  ● REC" else "",
                    color = if (isPgm || isPvw) Color.White.copy(alpha = 0.9f) else pal.textSecondary,
                    fontSize = 12.sp,
                    fontWeight = FontWeight.SemiBold
                )
            }
            Row(
                modifier = Modifier
                    .clip(RoundedCornerShape(8.dp))
                    .background(if (isPgm || isPvw) Color.Black.copy(alpha = 0.45f) else pal.pillTrack)
                    .padding(horizontal = 10.dp, vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Box(
                    modifier = Modifier
                        .size(8.dp)
                        .clip(CircleShape)
                        .background(if (ui.directorSpeaking) pal.amber else pal.textMuted)
                )
                Text(
                    text = if (ui.directorSpeaking) tr(ui.langUk, "IFB АКТИВНИЙ", "IFB ACTIVE")
                    else tr(ui.langUk, "ТИША", "IDLE"),
                    color = if (ui.directorSpeaking) pal.amber else fg.copy(alpha = 0.85f),
                    fontWeight = FontWeight.Bold,
                    fontSize = 11.sp
                )
            }
        }
        VuBar(
            dbfs = if (ui.listenMuted) -120f else ui.rxPeakDbfs,
            tint = if (ui.directorSpeaking) pal.amber else pal.green,
            track = if (isPgm || isPvw) Color.Black.copy(alpha = 0.28f) else pal.pillTrack
        )
    }
}

@Composable
private fun IsolatedGroupCard(
    ui: IntercomUiState,
    pal: StudioPalette,
    onJoin: (Int) -> Unit
) {
    val activeGrp = ui.activeGroup
    val accent = if (activeGrp != null) pal.groupColor(activeGrp.colorIdx) else pal.textMuted

    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(15.dp))
            .background(pal.card)
            .border(1.dp, if (activeGrp != null) accent.copy(alpha = 0.55f) else pal.border, RoundedCornerShape(15.dp))
            .padding(14.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Box(modifier = Modifier.size(9.dp).clip(CircleShape).background(accent))
            Spacer(Modifier.width(7.dp))
            Text(
                text = tr(ui.langUk, "ІЗОЛЬОВАНА ГРУПА", "ISOLATED GROUP"),
                color = pal.textSecondary,
                fontWeight = FontWeight.Bold,
                fontSize = 11.sp,
                modifier = Modifier.weight(1f)
            )
            Text(
                text = if (activeGrp != null && ui.groupPartyline)
                    tr(ui.langUk, "Ізоляція · Mix-Minus", "Isolated · Mix-Minus")
                else tr(ui.langUk, "Лише Режисер", "Director Only"),
                color = if (activeGrp != null) accent else pal.textMuted,
                fontSize = 11.sp,
                fontWeight = FontWeight.Medium
            )
        }

        if (ui.groups.isEmpty()) {
            Text(
                text = if (ui.isConnected)
                    tr(ui.langUk, "Очікування списку груп від пульта режисера…", "Syncing groups from Director Desk…")
                else tr(ui.langUk, "Підключіться до пульта, щоб обрати ізольовану групу.", "Connect to Director Desk to join a group."),
                color = pal.textMuted,
                fontSize = 12.sp
            )
        } else {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .horizontalScroll(rememberScrollState()),
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                GroupChip(
                    title = tr(ui.langUk, "Без групи", "No Group"),
                    color = pal.textSecondary,
                    selected = ui.assignedGroupId == 0,
                    onClick = { onJoin(0) }
                )
                for (grp in ui.groups) {
                    GroupChip(
                        title = "${grp.name} (${grp.memberCount})",
                        color = pal.groupColor(grp.colorIdx),
                        selected = ui.assignedGroupId == grp.id,
                        onClick = { onJoin(grp.id) }
                    )
                }
            }
        }
    }
}

@Composable
private fun GroupChip(title: String, color: Color, selected: Boolean, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .clip(RoundedCornerShape(10.dp))
            .background(if (selected) color else color.copy(alpha = 0.15f))
            .border(1.dp, color.copy(alpha = if (selected) 1f else 0.45f), RoundedCornerShape(10.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp)
    ) {
        Box(
            modifier = Modifier
                .size(7.dp)
                .clip(CircleShape)
                .background(if (selected) Color.White else color)
        )
        Text(
            text = title,
            color = if (selected) Color.White else color,
            fontWeight = FontWeight.SemiBold,
            fontSize = 13.sp
        )
    }
}

@Composable
private fun PttDeckCard(
    ui: IntercomUiState,
    pal: StudioPalette,
    modifier: Modifier,
    onPtt: (Boolean) -> Unit,
    onLatch: () -> Unit,
    onChime: () -> Unit,
    onMicMute: () -> Unit,
    onListenMute: () -> Unit
) {
    val tx = ui.isTransmitting
    val pttColor = when {
        ui.micMuted -> pal.textMuted
        tx -> pal.red
        else -> pal.blue
    }

    // Safety release if composable is disposed on screen rotation or lifecycle pause
    DisposableEffect(Unit) {
        onDispose { onPtt(false) }
    }

    Column(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(18.dp))
            .background(pal.card)
            .border(1.dp, if (tx) pal.red.copy(alpha = 0.6f) else pal.border, RoundedCornerShape(18.dp))
            .padding(16.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.SpaceBetween
    ) {
        Spacer(Modifier.height(4.dp))

        // Giant tactile circular Push-to-Talk pad
        Box(
            modifier = Modifier
                .size(214.dp)
                .clip(CircleShape)
                .background(pttColor.copy(alpha = if (tx) 0.22f else 0.11f))
                .pointerInput(Unit) {
                    awaitEachGesture {
                        awaitFirstDown(requireUnconsumed = false)
                        try {
                            onPtt(true)
                            waitForUpOrCancellation()
                        } finally {
                            onPtt(false)
                        }
                    }
                },
            contentAlignment = Alignment.Center
        ) {
            Box(
                modifier = Modifier
                    .size(182.dp)
                    .clip(CircleShape)
                    .background(if (tx) pal.red else pal.cardElevated)
                    .border(
                        width = if (tx) 4.dp else 2.5.dp,
                        color = if (tx) pal.red else pttColor.copy(alpha = 0.8f),
                        shape = CircleShape
                    ),
                contentAlignment = Alignment.Center
            ) {
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Icon(
                        imageVector = if (ui.micMuted) Icons.Default.MicOff else Icons.Default.Mic,
                        contentDescription = null,
                        tint = if (tx) Color.White else if (ui.micMuted) pal.red else pal.textPrimary,
                        modifier = Modifier.size(42.dp)
                    )
                    Text(
                        text = when {
                            ui.micMuted -> tr(ui.langUk, "МІК ВИМК", "MIC MUTED")
                            tx -> tr(ui.langUk, "ПЕРЕДАЧА", "LIVE TX")
                            else -> tr(ui.langUk, "ТРИМАЙТЕ PTT", "HOLD TO TALK")
                        },
                        color = if (tx) Color.White else pal.textPrimary,
                        fontWeight = FontWeight.ExtraBold,
                        fontSize = 15.sp
                    )
                    ui.activeGroup?.let { grp ->
                        Text(
                            text = grp.name,
                            color = if (tx) Color.White.copy(alpha = 0.92f) else pal.groupColor(grp.colorIdx),
                            fontWeight = FontWeight.SemiBold,
                            fontSize = 12.sp
                        )
                    }
                }
            }
        }

        Column(
            modifier = Modifier.fillMaxWidth(),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            VuBar(
                dbfs = if (ui.micMuted) -120f else ui.txPeakDbfs,
                tint = if (tx) pal.red else pal.blue,
                track = pal.pillTrack
            )
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                DeckActionBtn(Icons.Default.Lock, "LATCH", ui.latchActive, pal.blue, pal, Modifier.weight(1f), onLatch)
                DeckActionBtn(Icons.Default.Notifications, tr(ui.langUk, "ВИКЛИК", "CHIME"), ui.chimeActive, pal.amber, pal, Modifier.weight(1f), onChime)
                DeckActionBtn(if (ui.micMuted) Icons.Default.MicOff else Icons.Default.Mic, tr(ui.langUk, "МІК", "MIC"), ui.micMuted, pal.red, pal, Modifier.weight(1f), onMicMute)
                DeckActionBtn(if (ui.listenMuted) Icons.AutoMirrored.Filled.VolumeOff else Icons.Default.Headphones, tr(ui.langUk, "ІФБ", "IFB"), ui.listenMuted, pal.red, pal, Modifier.weight(1f), onListenMute)
            }
        }
    }
}

@Composable
private fun DeckActionBtn(
    icon: ImageVector,
    label: String,
    active: Boolean,
    accent: Color,
    pal: StudioPalette,
    modifier: Modifier,
    onClick: () -> Unit
) {
    Column(
        modifier = modifier
            .height(54.dp)
            .clip(RoundedCornerShape(12.dp))
            .background(if (active) accent else pal.pillTrack)
            .border(1.dp, if (active) accent else pal.border, RoundedCornerShape(12.dp))
            .clickable(onClick = onClick),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center
    ) {
        Icon(icon, contentDescription = null, tint = if (active) Color.White else pal.textSecondary, modifier = Modifier.size(18.dp))
        Spacer(Modifier.height(3.dp))
        Text(label, color = if (active) Color.White else pal.textSecondary, fontWeight = FontWeight.Bold, fontSize = 11.sp)
    }
}

@Composable
private fun VuBar(dbfs: Float, tint: Color, track: Color) {
    val norm = ((dbfs.coerceIn(-60f, 0f) + 60f) / 60f).coerceIn(0f, 1f)
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(7.dp)
            .clip(CircleShape)
            .background(track)
    ) {
        Box(
            modifier = Modifier
                .fillMaxWidth(norm)
                .fillMaxHeight()
                .clip(CircleShape)
                .background(tint)
        )
    }
}
