package com.denartes.bygdoketernal

import org.junit.Assert.assertEquals
import org.junit.Test

class ServerControlButtonTest {
    @Test
    fun `enabled button uses green for start and red for stop`() {
        assertEquals(R.drawable.btn_green, serverControlBackground(running = false, enabled = true))
        assertEquals(R.drawable.btn_red, serverControlBackground(running = true, enabled = true))
    }

    @Test
    fun `disabled artwork takes precedence over running state`() {
        assertEquals(R.drawable.btn_disabled, serverControlBackground(running = false, enabled = false))
        assertEquals(R.drawable.btn_disabled, serverControlBackground(running = true, enabled = false))
    }
}
