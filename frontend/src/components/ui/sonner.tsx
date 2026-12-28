import { Toaster as Sonner, type ToasterProps } from "sonner"

function Toaster(props: ToasterProps) {
  return (
    <Sonner
      position="bottom-right"
      richColors
      closeButton
      toastOptions={{
        className: "border border-border bg-card text-card-foreground shadow-lg",
      }}
      {...props}
    />
  )
}

export { Toaster }
