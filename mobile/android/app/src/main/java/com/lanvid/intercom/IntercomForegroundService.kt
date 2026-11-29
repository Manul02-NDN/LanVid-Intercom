package com.lanvid.intercom

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import androidx.core.app.NotificationCompat

/**
 * Foreground microphone service keeping LanVid Intercom UDP polling & full-duplex audio
 * running reliably even when the phone screen is locked.
 */
class IntercomForegroundService : Service() {
    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == ACTION_STOP) {
            stopForeground(STOP_FOREGROUND_REMOVE)
            // stopSelf(startId), not stopSelf(): a startForegroundService() queued right after this STOP
            // (connect() = disconnect() + connect) must still reach startForeground(), otherwise Android
            // kills the app with ForegroundServiceDidNotStartInTimeException.
            stopSelf(startId)
            return START_NOT_STICKY
        }

        val deskName = intent?.getStringExtra(EXTRA_DESK_NAME) ?: "LanVid Intercom"
        val channelId = "lanvid_intercom_active"
        val nm = getSystemService(NotificationManager::class.java)
        if (nm.getNotificationChannel(channelId) == null) {
            nm.createNotificationChannel(
                NotificationChannel(
                    channelId,
                    "LanVid Intercom Active",
                    NotificationManager.IMPORTANCE_LOW
                )
            )
        }

        val openIntent = PendingIntent.getActivity(
            this,
            0,
            Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )

        val notification: Notification = NotificationCompat.Builder(this, channelId)
            .setSmallIcon(android.R.drawable.ic_btn_speak_now)
            .setContentTitle("LanVid Intercom · $deskName")
            .setContentText("Full-duplex 16 kbps FEC intercom active")
            .setOngoing(true)
            .setContentIntent(openIntent)
            .build()

        if (Build.VERSION.SDK_INT >= 30) {
            startForeground(
                NOTIFICATION_ID,
                notification,
                ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE
            )
        } else {
            startForeground(NOTIFICATION_ID, notification)
        }
        return START_STICKY
    }

    companion object {
        private const val NOTIFICATION_ID = 5024
        private const val ACTION_STOP = "com.lanvid.intercom.STOP"
        private const val EXTRA_DESK_NAME = "desk_name"

        fun start(context: Context, deskName: String) {
            val i = Intent(context, IntercomForegroundService::class.java).apply {
                putExtra(EXTRA_DESK_NAME, deskName)
            }
            if (Build.VERSION.SDK_INT >= 26) context.startForegroundService(i)
            else context.startService(i)
        }

        fun stop(context: Context) {
            val i = Intent(context, IntercomForegroundService::class.java).apply {
                action = ACTION_STOP
            }
            context.startService(i)
        }
    }
}
