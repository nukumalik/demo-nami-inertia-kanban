import type { FormEvent } from "react"
import { Link, useForm } from "@inertiajs/react"
import { Kanban } from "lucide-react"
import { Button } from "@/components/ui/button"
import { Card, CardContent, CardDescription, CardHeader, CardTitle } from "@/components/ui/card"
import { Input } from "@/components/ui/input"
import { Label } from "@/components/ui/label"
import { Toaster } from "@/components/ui/sonner"

interface RegisterProps {
  error?: string | null
  name?: string
  email?: string
}

export default function Register({ error, name = "", email = "" }: RegisterProps) {
  const { data, setData, post, processing } = useForm({
    name,
    email,
    password: "",
  })

  const handleSubmit = (e: FormEvent) => {
    e.preventDefault()
    post("/register")
  }

  return (
    <div className="relative flex min-h-screen flex-col items-center justify-center bg-background px-4 py-12">
      <div
        aria-hidden="true"
        className="pointer-events-none fixed inset-x-0 top-0 h-72 bg-[radial-gradient(ellipse_at_top,_rgba(16,185,129,0.08),_rgba(37,99,235,0.04)_45%,_transparent_75%)]"
      />

      <div className="relative z-10 w-full max-w-sm">
        <div className="mb-6 flex items-center justify-center gap-2.5">
          <span className="flex h-9 w-9 items-center justify-center rounded-lg bg-primary text-primary-foreground shadow-xs">
            <Kanban className="h-5 w-5" />
          </span>
          <span className="text-xl font-semibold tracking-tight">NamiFlow</span>
        </div>

        <Card>
          <CardHeader className="space-y-1">
            <CardTitle className="text-xl">Create account</CardTitle>
            <CardDescription>Start organizing your issues in seconds.</CardDescription>
          </CardHeader>
          <CardContent>
            <form onSubmit={handleSubmit} className="space-y-4">
              {error && (
                <div className="rounded-md border border-destructive/30 bg-destructive/10 px-3 py-2 text-xs font-medium text-destructive">
                  {error}
                </div>
              )}

              <div className="space-y-1.5">
                <Label htmlFor="name">Name</Label>
                <Input
                  id="name"
                  type="text"
                  autoComplete="name"
                  required
                  placeholder="Alex Builder"
                  value={data.name}
                  onChange={(e) => setData("name", e.target.value)}
                />
              </div>

              <div className="space-y-1.5">
                <Label htmlFor="email">Email</Label>
                <Input
                  id="email"
                  type="email"
                  autoComplete="email"
                  required
                  placeholder="alex@example.com"
                  value={data.email}
                  onChange={(e) => setData("email", e.target.value)}
                />
              </div>

              <div className="space-y-1.5">
                <Label htmlFor="password">Password</Label>
                <Input
                  id="password"
                  type="password"
                  autoComplete="new-password"
                  minLength={6}
                  required
                  placeholder="At least 6 characters"
                  value={data.password}
                  onChange={(e) => setData("password", e.target.value)}
                />
              </div>

              <Button type="submit" className="w-full" disabled={processing}>
                {processing ? "Creating account..." : "Create account"}
              </Button>
            </form>

            <p className="mt-4 text-center text-xs text-muted-foreground">
              Already have an account?{" "}
              <Link href="/login" className="font-medium text-primary hover:underline">
                Sign in
              </Link>
            </p>
          </CardContent>
        </Card>
      </div>

      <Toaster />
    </div>
  )
}
