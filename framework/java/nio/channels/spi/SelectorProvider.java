package java.nio.channels.spi;

import java.io.IOException;
import java.nio.channels.DatagramChannel;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;

public abstract class SelectorProvider {
    protected SelectorProvider() {}

    public static SelectorProvider provider() {
        return KuSelectorProvider.INSTANCE;
    }

    public abstract DatagramChannel openDatagramChannel() throws IOException;
    public abstract AbstractSelector openSelector() throws IOException;
    public abstract ServerSocketChannel openServerSocketChannel() throws IOException;
    public abstract SocketChannel openSocketChannel() throws IOException;
}
