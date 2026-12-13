package com.lanvid.intercom.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import com.lanvid.intercom.DiscoveredDesk
import com.lanvid.intercom.IntercomUiState
import com.lanvid.intercom.LanDeskDiscovery

@Composable
fun ConnectDeskDialog(
    ui: IntercomUiState,
    desks: List<DiscoveredDesk>,
    pal: StudioPalette,
    onRefresh: () -> Unit,
    onConnect: (String, Int, String?) -> Unit,
    onDisconnect: () -> Unit,
    onDismiss: () -> Unit
) {
    var ipText by remember { mutableStateOf(ui.connectedIp.ifEmpty { "198.51.100.10" }) }
    var portText by remember { mutableStateOf(ui.connectedPort.toString()) }

    Dialog(onDismissRequest = onDismiss) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(18.dp))
                .background(pal.card)
                .border(1.dp, pal.border, RoundedCornerShape(18.dp))
                .padding(18.dp)
                .verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(12.dp)
        ) {
            Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = tr(ui.langUk, "Підключення пульта", "Connect Director Desk"),
                    color = pal.textPrimary,
                    fontWeight = FontWeight.Bold,
                    fontSize = 17.sp,
                    modifier = Modifier.weight(1f)
                )
                TextButton(onClick = onRefresh) {
                    Text(tr(ui.langUk, "Сканувати", "Scan"), color = pal.blue)
                }
            }

            if (ui.isConnected) {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(12.dp))
                        .background(pal.cardElevated)
                        .border(1.dp, pal.green.copy(alpha = 0.5f), RoundedCornerShape(12.dp))
                        .padding(12.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(ui.connectedDeskName, color = pal.textPrimary, fontWeight = FontWeight.Bold, fontSize = 14.sp)
                        Text("${ui.connectedIp}:${ui.connectedPort}", color = pal.green, fontFamily = FontFamily.Monospace, fontSize = 12.sp)
                    }
                    TextButton(onClick = onDisconnect) {
                        Text(tr(ui.langUk, "Відключити", "Disconnect"), color = pal.red)
                    }
                }
            }

            Text(
                text = tr(ui.langUk, "Знайдені у Wi-Fi / LAN", "Discovered on Wi-Fi / LAN"),
                color = pal.textSecondary,
                fontWeight = FontWeight.SemiBold,
                fontSize = 12.sp
            )

            if (desks.isEmpty()) {
                Text(
                    text = tr(ui.langUk, "Пульти не знайдено. Перевірте Wi-Fi або введіть IP нижче.", "No desks found yet. Check Wi-Fi or enter IP below."),
                    color = pal.textMuted,
                    fontSize = 12.sp
                )
            } else {
                for (desk in desks) {
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(12.dp))
                            .background(pal.cardElevated)
                            .clickable { onConnect(desk.ip, desk.port, desk.name) }
                            .padding(12.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text(desk.name, color = pal.textPrimary, fontWeight = FontWeight.SemiBold, fontSize = 14.sp)
                            Text("${desk.ip}:${desk.port} · ${desk.source}", color = pal.textSecondary, fontFamily = FontFamily.Monospace, fontSize = 11.sp)
                        }
                        Box(
                            modifier = Modifier
                                .clip(RoundedCornerShape(8.dp))
                                .background(pal.blue)
                                .padding(horizontal = 12.dp, vertical = 6.dp)
                        ) {
                            Text(tr(ui.langUk, "Підключити", "Connect"), color = Color.White, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                        }
                    }
                }
            }

            HorizontalDivider(color = pal.border)

            Text(
                text = tr(ui.langUk, "Ручне введення IP або URI lanvid://", "Manual IP:Port or lanvid:// URI"),
                color = pal.textSecondary,
                fontWeight = FontWeight.SemiBold,
                fontSize = 12.sp
            )

            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(
                    value = ipText,
                    onValueChange = { ipText = it },
                    label = { Text("IP / URI") },
                    singleLine = true,
                    modifier = Modifier.weight(1f)
                )
                OutlinedTextField(
                    value = portText,
                    onValueChange = { portText = it },
                    label = { Text("Port") },
                    singleLine = true,
                    modifier = Modifier.width(88.dp)
                )
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.End)
            ) {
                TextButton(onClick = onDismiss) {
                    Text(tr(ui.langUk, "Закрити", "Close"), color = pal.textSecondary)
                }
                Button(
                    onClick = {
                        val parsed = LanDeskDiscovery.parseQrUri(ipText)
                        if (parsed != null && ipText.startsWith("lanvid://", ignoreCase = true)) {
                            onConnect(parsed.first, parsed.second, parsed.third)
                        } else {
                            onConnect(ipText, portText.toIntOrNull() ?: 5024, null)
                        }
                    },
                    colors = ButtonDefaults.buttonColors(containerColor = pal.blue)
                ) {
                    Text(tr(ui.langUk, "Підключити", "Connect"), color = Color.White)
                }
            }
        }
    }
}

@Composable
fun SettingsDialog(
    ui: IntercomUiState,
    pal: StudioPalette,
    onUpdate: (IntercomUiState) -> Unit,
    onDismiss: () -> Unit
) {
    var draft by remember { mutableStateOf(ui) }

    Dialog(onDismissRequest = onDismiss) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(18.dp))
                .background(pal.card)
                .border(1.dp, pal.border, RoundedCornerShape(18.dp))
                .padding(18.dp)
                .verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text(
                text = tr(draft.langUk, "Налаштування LanVid Intercom", "LanVid Intercom Settings"),
                color = pal.textPrimary,
                fontWeight = FontWeight.Bold,
                fontSize = 17.sp
            )

            OutlinedTextField(
                value = draft.stationLabel,
                onValueChange = { draft = draft.copy(stationLabel = it) },
                label = { Text(tr(draft.langUk, "Ім'я оператора / станції", "Operator Label")) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )

            Text(
                text = tr(draft.langUk, "Бітрейт Opus (розбірливість / малий трафік)", "Opus Bitrate (Low Bandwidth)"),
                color = pal.textSecondary,
                fontSize = 12.sp
            )
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                for (br in listOf(12, 16, 24)) {
                    FilterChip(
                        selected = draft.bitrateKbps == br,
                        onClick = { draft = draft.copy(bitrateKbps = br) },
                        label = { Text("$br kbps") }
                    )
                }
            }

            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                FilterChip(
                    selected = draft.frameMs == 20,
                    onClick = { draft = draft.copy(frameMs = 20) },
                    label = { Text("20 ms (FEC)") }
                )
                FilterChip(
                    selected = draft.frameMs == 10,
                    onClick = { draft = draft.copy(frameMs = 10) },
                    label = { Text("10 ms") }
                )
            }

            SettingSwitchRow(tr(draft.langUk, "Захист втрат (Opus In-Band FEC)", "Opus In-Band FEC"), draft.inbandFec, pal) {
                draft = draft.copy(inbandFec = it)
            }
            SettingSwitchRow(tr(draft.langUk, "Тиша 0 кбіт/с у паузах (DTX)", "Silence Suppression (DTX)"), draft.dtxEnabled, pal) {
                draft = draft.copy(dtxEnabled = it)
            }
            SettingSwitchRow(tr(draft.langUk, "Підсилення розбірливості мови", "Speech Clarity (160Hz + 2.8kHz)"), draft.speechClarity, pal) {
                draft = draft.copy(speechClarity = it)
            }
            SettingSwitchRow(tr(draft.langUk, "Wi-Fi 1+1 захист дублюванням", "Wi-Fi 1+1 Redundancy"), draft.wifiRedundancy, pal) {
                draft = draft.copy(wifiRedundancy = it)
            }

            HorizontalDivider(color = pal.border)

            SettingSwitchRow(tr(draft.langUk, "Темна тема LanVid Studio", "Dark Studio Theme"), draft.darkTheme, pal) {
                draft = draft.copy(darkTheme = it)
            }
            SettingSwitchRow("Українська / English", draft.langUk, pal) {
                draft = draft.copy(langUk = it)
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.End)
            ) {
                TextButton(onClick = onDismiss) {
                    Text(tr(draft.langUk, "Скасувати", "Cancel"), color = pal.textSecondary)
                }
                Button(
                    onClick = {
                        onUpdate(draft)
                        onDismiss()
                    },
                    colors = ButtonDefaults.buttonColors(containerColor = pal.blue)
                ) {
                    Text(tr(draft.langUk, "Зберегти", "Save"), color = Color.White)
                }
            }
        }
    }
}

@Composable
private fun SettingSwitchRow(
    label: String,
    checked: Boolean,
    pal: StudioPalette,
    onChecked: (Boolean) -> Unit
) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Text(label, color = pal.textPrimary, fontSize = 13.sp, modifier = Modifier.weight(1f))
        Switch(checked = checked, onCheckedChange = onChecked)
    }
}
