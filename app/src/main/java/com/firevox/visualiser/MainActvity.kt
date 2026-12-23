package com.firevox.visualizer

import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.view.View
import android.widget.Button
import android.widget.ProgressBar
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import java.io.IOException

class MainActivity : AppCompatActivity() {

    private lateinit var tvStatus: TextView
    private lateinit var tvSelectedFile: TextView
    private lateinit var progressBar: ProgressBar
    private lateinit var btnPickWav: Button
    private lateinit var btnStartExport: Button

    private var selectedWavUri: Uri? = null

    private val pickWavLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            selectedWavUri = uri
            val fileName = queryDisplayName(uri) ?: "tanlangan_audio.wav"
            tvSelectedFile.text = "Fayl: $fileName"
            btnStartExport.isEnabled = true
            updateStatus("WAV fayl tanlandi. Eksportni boshlash mumkin.", indeterminate = false, progress = 0)
        } else {
            updateStatus("Fayl tanlash bekor qilindi.", indeterminate = false, progress = 0)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        tvStatus = findViewById(R.id.tvStatus)
        tvSelectedFile = findViewById(R.id.tvSelectedFile)
        progressBar = findViewById(R.id.progressBar)
        btnPickWav = findViewById(R.id.btnPickWav)
        btnStartExport = findViewById(R.id.btnStartExport)

        btnStartExport.isEnabled = false
        updateStatus("Boshlash uchun WAV faylni tanlang.", indeterminate = false, progress = 0)

        btnPickWav.setOnClickListener {
            pickWavLauncher.launch(arrayOf("audio/wav", "audio/x-wav", "*/*"))
        }

        btnStartExport.setOnClickListener {
            val uri = selectedWavUri
            if (uri == null) {
                updateStatus("Avval WAV fayl tanlang.", indeterminate = false, progress = 0)
                return@setOnClickListener
            }
            inspectWavHeader(uri)
        }
    }

    // Tanlangan WAV faylning dastlabki baytlarini tekshirib, jarayon holatini yangilash
    private fun inspectWavHeader(uri: Uri) {
        btnPickWav.isEnabled = false
        btnStartExport.isEnabled = false
        updateStatus("WAV fayl o'qilmoqda...", indeterminate = true, progress = 0)

        Thread {
            try {
                contentResolver.openInputStream(uri)?.use { input ->
                    val header = ByteArray(12)
                    val read = input.read(header)
                    val isRiffWave = read == 12 &&
                        header[0] == 'R'.code.toByte() &&
                        header[1] == 'I'.code.toByte() &&
                        header[2] == 'F'.code.toByte() &&
                        header[3] == 'F'.code.toByte() &&
                        header[8] == 'W'.code.toByte() &&
                        header[9] == 'A'.code.toByte() &&
                        header[10] == 'V'.code.toByte() &&
                        header[11] == 'E'.code.toByte()

                    runOnUiThread {
                        btnPickWav.isEnabled = true
                        btnStartExport.isEnabled = true
                        if (isRiffWave) {
                            updateStatus(
                                "RIFF/WAVE sarlavhasi aniqlandi. Keyingi bosqichda FFT va MediaCodec/MediaMuxer ishga tushadi.",
                                indeterminate = false,
                                progress = 25
                            )
                        } else {
                            updateStatus(
                                "Ogohlantirish: fayl standart RIFF/WAVE bo'lmasligi mumkin.",
                                indeterminate = false,
                                progress = 0
                            )
                        }
                    }
                } ?: runOnUiThread {
                    btnPickWav.isEnabled = true
                    btnStartExport.isEnabled = true
                    updateStatus("Faylni ochib bo'lmadi.", indeterminate = false, progress = 0)
                }
            } catch (e: IOException) {
                runOnUiThread {
                    btnPickWav.isEnabled = true
                    btnStartExport.isEnabled = true
                    updateStatus("O'qishda xatolik: ${e.localizedMessage ?: "noma'lum xato"}", indeterminate = false, progress = 0)
                }
            }
        }.start()
    }

    private fun queryDisplayName(uri: Uri): String? {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { cursor ->
            if (cursor.moveToFirst()) {
                val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (idx >= 0) {
                    return cursor.getString(idx)
                }
            }
        }
        return null
    }

    private fun updateStatus(message: String, indeterminate: Boolean, progress: Int) {
        tvStatus.text = message
        progressBar.visibility = View.VISIBLE
        progressBar.isIndeterminate = indeterminate
        if (!indeterminate) {
            progressBar.progress = progress.coerceIn(0, 100)
        }
    }
}
