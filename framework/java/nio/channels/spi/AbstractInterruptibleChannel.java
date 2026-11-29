package java.nio.channels.spi;

import java.io.IOException;
import java.nio.channels.Channel;
import java.nio.channels.InterruptibleChannel;

public abstract class AbstractInterruptibleChannel implements Channel, InterruptibleChannel {
    private final Object closeLock = new Object();
    private volatile boolean open = true;

    protected AbstractInterruptibleChannel() {}

    @Override
    public void close() throws IOException {
        synchronized (closeLock) {
            if (!open) return;
            open = false;
            implCloseChannel();
        }
    }

    protected abstract void implCloseChannel() throws IOException;

    @Override
    public boolean isOpen() {
        return open;
    }

    protected final void begin() {}

    protected final void end(boolean completed) {}
}
