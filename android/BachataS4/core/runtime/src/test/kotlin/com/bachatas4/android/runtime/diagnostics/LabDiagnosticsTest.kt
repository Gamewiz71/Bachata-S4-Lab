package com.bachatas4.android.runtime.diagnostics

import org.junit.Assert.assertTrue
import org.junit.Test

class LabDiagnosticsTest {
    @Test
    fun countsKnownCompatibilityIndicators() {
        val result = LabDiagnostics.compatibilitySummary(listOf(
            "Linker: Stub resolved example\nLinker: Stub resolved example\nDevice lost\n",
            "normal frame",
        ))
        assertTrue(result.contains("2 Linker: Stub resolved example"))
        assertTrue(result.contains("1 Device lost"))
        assertTrue(result.contains("log occurrences"))
    }
    @Test
    fun emptyLogsDoNotClaimCompatibility() {
        assertTrue(LabDiagnostics.compatibilitySummary(emptyList()).contains("does not establish compatibility"))
    }
}
