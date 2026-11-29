package com.lanvid.intercom.ui

import androidx.compose.ui.graphics.Color

data class StudioPalette(
    val canvas: Color,
    val card: Color,
    val cardElevated: Color,
    val border: Color,
    val pillTrack: Color,
    val textPrimary: Color,
    val textSecondary: Color,
    val textMuted: Color,
    val blue: Color,
    val green: Color,
    val purple: Color,
    val amber: Color,
    val red: Color
) {
    fun groupColor(colorIdx: Int): Color = when (Math.floorMod(colorIdx, 8)) {
        0 -> blue
        1 -> green
        2 -> purple
        3 -> amber
        4 -> red
        5 -> Color(0xFF2EC7C7) // Teal
        6 -> Color(0xFFEB6BAE) // Pink
        else -> Color(0xFF7A8FF5) // Indigo
    }

    companion object {
        val Dark = StudioPalette(
            canvas = Color(0xFF1A1A1D),
            card = Color(0xFF26262B),
            cardElevated = Color(0xFF303036),
            border = Color(0xFF383840),
            pillTrack = Color(0xFF2F2F36),
            textPrimary = Color(0xFFF2F2F7),
            textSecondary = Color(0xFFAEAEB8),
            textMuted = Color(0xFF7A7A86),
            blue = Color(0xFF6490E2),
            green = Color(0xFF68CE67),
            purple = Color(0xFFA46CF5),
            amber = Color(0xFFE5A043),
            red = Color(0xFFF25F5C)
        )

        val Light = StudioPalette(
            canvas = Color(0xFFF3F3F6),
            card = Color(0xFFFFFFFF),
            cardElevated = Color(0xFFF7F7FA),
            border = Color(0xFFDCDCE2),
            pillTrack = Color(0xFFE6E6EE),
            textPrimary = Color(0xFF1C1C21),
            textSecondary = Color(0xFF52525E),
            textMuted = Color(0xFF848494),
            blue = Color(0xFF3B70D8),
            green = Color(0xFF2EA64A),
            purple = Color(0xFF864AE2),
            amber = Color(0xFFCC7B14),
            red = Color(0xFFDC3E3B)
        )

        fun forTheme(dark: Boolean): StudioPalette = if (dark) Dark else Light
    }
}

fun tr(uk: Boolean, ukText: String, enText: String): String = if (uk) ukText else enText
