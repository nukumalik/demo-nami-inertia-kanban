import { useEffect, useRef, useState, type ReactNode } from "react"
import { Link, router, usePage } from "@inertiajs/react"
import { Kanban, LogOut, Moon, Sun, User } from "lucide-react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuLabel,
  DropdownMenuSeparator,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Toaster } from "@/components/ui/sonner"
import type { SharedProps } from "@/types"

const THEME_STORAGE_KEY = "namiflow-theme"

interface LayoutProps {
  children: ReactNode
}

export function Layout({ children }: LayoutProps) {
  const { auth, flash } = usePage<SharedProps>().props
  const lastFlashRef = useRef<string>("")
  const [isDark, setIsDark] = useState<boolean>(() => {
    if (typeof document === "undefined") return false
    return document.documentElement.classList.contains("dark")
  })

  useEffect(() => {
    if (!flash || !flash.message) return
    const key = `${flash.kind}:${flash.message}`
    if (lastFlashRef.current === key) return
    lastFlashRef.current = key
    if (flash.kind === "error") {
      toast.error(flash.message)
    } else {
      toast.success(flash.message)
    }
  }, [flash])

  const toggleTheme = () => {
    const next = !isDark
    setIsDark(next)
    document.documentElement.classList.toggle("dark", next)
    try {
      localStorage.setItem(THEME_STORAGE_KEY, next ? "dark" : "light")
    } catch {
      // ignore storage failures
    }
  }

  const handleLogout = () => {
    router.post("/logout")
  }

  return (
    <div className="min-h-screen bg-background text-foreground">
      <header className="sticky top-0 z-30 h-14 border-b border-border/80 bg-background/85 backdrop-blur">
        <div className="mx-auto flex h-full max-w-7xl items-center justify-between px-4 sm:px-6 lg:px-8">
          <Link href={auth ? "/board" : "/login"} className="flex items-center gap-2.5">
            <span className="flex h-8 w-8 items-center justify-center rounded-lg bg-primary text-primary-foreground shadow-xs">
              <Kanban className="h-4 w-4" />
            </span>
            <span className="text-base font-semibold tracking-tight">NamiFlow</span>
          </Link>

          <div className="flex items-center gap-2">
            <Button
              type="button"
              variant="ghost"
              size="icon"
              onClick={toggleTheme}
              aria-label={isDark ? "Switch to light mode" : "Switch to dark mode"}
              title={isDark ? "Light mode" : "Dark mode"}
            >
              {isDark ? <Sun className="h-4 w-4" /> : <Moon className="h-4 w-4" />}
            </Button>

            {auth && (
              <DropdownMenu>
                <DropdownMenuTrigger asChild>
                  <Button variant="outline" size="sm" className="gap-2">
                    <User className="h-3.5 w-3.5 text-muted-foreground" />
                    <span className="hidden sm:inline max-w-[140px] truncate">{auth.name}</span>
                  </Button>
                </DropdownMenuTrigger>
                <DropdownMenuContent align="end" className="w-56">
                  <DropdownMenuLabel className="flex flex-col gap-0.5 py-2">
                    <span className="text-sm font-medium text-foreground truncate">{auth.name}</span>
                    <span className="text-xs font-normal text-muted-foreground truncate">
                      {auth.email}
                    </span>
                  </DropdownMenuLabel>
                  <DropdownMenuSeparator />
                  <DropdownMenuItem
                    onSelect={handleLogout}
                    className="text-destructive focus:text-destructive"
                  >
                    <LogOut className="h-4 w-4" />
                    Sign out
                  </DropdownMenuItem>
                </DropdownMenuContent>
              </DropdownMenu>
            )}
          </div>
        </div>
      </header>

      <main className="mx-auto max-w-7xl px-4 py-6 sm:px-6 lg:px-8">{children}</main>
      <Toaster theme={isDark ? "dark" : "light"} />
    </div>
  )
}
