package java.security;

import java.io.Serializable;

/** Abstract base for Java security permissions. */
public abstract class Permission implements Serializable {
    private static final long serialVersionUID = -5636570222231596674L;
    private final String name;

    public Permission(String name) {
        this.name = name;
    }

    public final String getName() {
        return name;
    }

    public abstract boolean implies(Permission permission);

    public abstract String getActions();

    public void checkGuard(Object object) {
    }
}
